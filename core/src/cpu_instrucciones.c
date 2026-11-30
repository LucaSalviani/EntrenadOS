#include "cpu_instrucciones.h"
 
char *fetch (int socket_placa, uint32_t jid, uint32_t pc, t_log *logger) {
    // Armo el buffer de pedido con JID y PC
    t_buffer *buffer = buffer_create();
    buffer_pack(buffer, &jid, sizeof(uint32_t));
    buffer_pack(buffer, &pc, sizeof(uint32_t));

    //Envio el pedido a Placa
    stream_send(socket_placa, OP_FETCH_INSTRUCCION, buffer);
    buffer_destroy(buffer);

    //Espero la respuesta de Placa
    int op_code = stream_recv_header(socket_placa);
    if (op_code != OP_RESPUESTA_FETCH) {
        
        log_error(logger, "Respuesta inesperada o error de Placa en fetch, se recibio: %d", op_code);
        if (op_code != -1) {
            stream_recv_empty((socket_placa));
        }
        return NULL;
    }

    //Recibo el buffer con la instrucción serializada 
    t_buffer *buffer_respuesta = buffer_create();
    stream_recv_buffer(socket_placa, buffer_respuesta);

    //Desempaqueto el string (instruccion) del buffer
    char *instruccion = buffer_unpack_string(buffer_respuesta);
    buffer_destroy(buffer_respuesta);

    //Loggeo el fetch instruccion
    log_info(logger, "## JID: %u - FETCH - Program Counter: %u", jid, pc);

    return instruccion; 
}

t_tipo_instruccion parsear_instruccion(const char *instruccion_str) {
    if (instruccion_str == NULL) return INSTR_DESCONOCIDA;
    // CP2
    if (strcmp(instruccion_str, "NOOP")              == 0) return INSTR_NOOP;
    if (strcmp(instruccion_str, "SET")               == 0) return INSTR_SET;
    if (strcmp(instruccion_str, "SUM")               == 0) return INSTR_SUM;
    if (strcmp(instruccion_str, "SUB")               == 0) return INSTR_SUB;
    if (strcmp(instruccion_str, "JNZ")               == 0) return INSTR_JNZ;
    if (strcmp(instruccion_str, "INIT_JOB")          == 0) return INSTR_INIT_JOB;
    if (strcmp(instruccion_str, "EXIT")              == 0) return INSTR_EXIT;
    if (strcmp(instruccion_str, "FORWARD")           == 0) return INSTR_FORWARD;
    if (strcmp(instruccion_str, "BACKWARD")          == 0) return INSTR_BACKWARD;
    if (strcmp(instruccion_str, "UPDATE")            == 0) return INSTR_UPDATE;
    if (strcmp(instruccion_str, "ALLOC")             == 0) return INSTR_ALLOC;
    if (strcmp(instruccion_str, "FREE")              == 0) return INSTR_FREE;
    if (strcmp(instruccion_str, "LOAD_BATCH")        == 0) return INSTR_LOAD_BATCH;
    if (strcmp(instruccion_str, "LABEL")             == 0) return INSTR_LABEL;
    if (strcmp(instruccion_str, "REPORT")            == 0) return INSTR_REPORT;
    if (strcmp(instruccion_str, "SAVE_CHECKPOINT")   == 0) return INSTR_SAVE_CHECKPOINT;
    if (strcmp(instruccion_str, "LOAD_CHECKPOINT")   == 0) return INSTR_LOAD_CHECKPOINT;
    if (strcmp(instruccion_str, "DELETE_CHECKPOINT") == 0) return INSTR_DELETE_CHECKPOINT;
    return INSTR_DESCONOCIDA;
}

t_instruccion* decode(char *linea_instruccion) {
    if (linea_instruccion == NULL) {
        return NULL;
    }

    t_instruccion* instr = malloc(sizeof(t_instruccion));
    instr->cant_parametros = 0;
    for (int i = 0; i < 4; i++) {
        instr->parametros[i] = NULL;        
    }
    
    // Dividimos la linea de instrucción por espacios
    char **tokens = string_split(linea_instruccion, " ");
    int cantidad_tokens = string_array_size(tokens);

    if (cantidad_tokens == 0) {
        instr->tipo = INSTR_DESCONOCIDA;
        string_array_destroy(tokens);
        return instr;
    }

    // El primer token es el tipo de instrucción
    instr->tipo = parsear_instruccion(tokens[0]);

    // Los siguientes tokens son parámetros (máx 4)
    int cant_parametros = cantidad_tokens - 1;
    if (cant_parametros > 4) {
        cant_parametros = 4;
    }

    for (int i = 0; i < cant_parametros; i++) {
        instr->parametros[i] = strdup(tokens[i+1]);
        instr->cant_parametros++;
    }

    // Liberamos el array auxiliar de tokens y retorno la instruccion
    string_array_destroy(tokens);
    return instr;
}

void destruir_instruccion(t_instruccion *instr) {
    if (instr == NULL) return;
    for (int i = 0; i < instr->cant_parametros; i++) {
        if (instr->parametros[i] != NULL) {
            free (instr->parametros[i]);
        }
    }
    free (instr);
}

uint32_t *obtener_registro (t_registros_core *registros, const char *nombre_reg) {
    if (strcmp(nombre_reg, "PC") == 0) return &(registros->PC);
    if (strcmp(nombre_reg, "AX") == 0) return &(registros->AX);
    if (strcmp(nombre_reg, "BX") == 0) return &(registros->BX);
    if (strcmp(nombre_reg, "CX") == 0) return &(registros->CX);
    if (strcmp(nombre_reg, "DX") == 0) return &(registros->DX);
    if (strcmp(nombre_reg, "P0") == 0) return &(registros->P0);
    if (strcmp(nombre_reg, "P1") == 0) return &(registros->P1);
    if (strcmp(nombre_reg, "P2") == 0) return &(registros->P2);
    if (strcmp(nombre_reg, "P3") == 0) return &(registros->P3);
    if (strcmp(nombre_reg, "P4") == 0) return &(registros->P4);
    if (strcmp(nombre_reg, "P5") == 0) return &(registros->P5);
    if (strcmp(nombre_reg, "E1") == 0) return &(registros->E1);
    if (strcmp(nombre_reg, "E2") == 0) return &(registros->E2);
    if (strcmp(nombre_reg, "E3") == 0) return &(registros->E3);
    return NULL;
}

// Función que devuelve el valor numérico del parámetro, ya sea un número o un registro 
uint32_t leer_valor(t_registros_core *registros, const char *parametro) {
    uint32_t *reg = obtener_registro(registros, parametro);
    if (reg != NULL) {
        return *reg;    // Si era un registro, devolvemos su contenido (valor numérico)
    }
    return (uint32_t)atoi(parametro);   // No era un registro, devolvemos su valor numérico (uint32_t)
}

t_resultado_execute execute(t_instruccion *instr, t_registros_core *registros, uint32_t jid, t_log *logger) {
    switch(instr->tipo) {
        case INSTR_NOOP:
            // No operation
            return EXEC_OK;
        
        case INSTR_SET:
            //Asigna al registro el valor pasado como parámetro, que podrá ser un número o el contenido de otro registro.
            *obtener_registro(registros, instr->parametros[0]) = leer_valor(registros, instr->parametros[1]);
            if (strcmp(instr->parametros[0], "PC") == 0) {
                return EXEC_PC_MODIFICADO;
            }
            return EXEC_OK;

        case INSTR_SUM: 
            //Suma al registro el valor pasado como parámetro.
            *obtener_registro(registros, instr->parametros[0]) += leer_valor(registros, instr->parametros[1]);
            if (strcmp(instr->parametros[0], "PC") == 0) {
                return EXEC_PC_MODIFICADO;
            }
            return EXEC_OK;
        
        case INSTR_SUB:
            //Resta al registro el valor pasado como parámetro.
            *obtener_registro(registros, instr->parametros[0]) -= leer_valor(registros, instr->parametros[1]);
            if (strcmp(instr->parametros[0], "PC") == 0) {
                return EXEC_PC_MODIFICADO;
            }
            return EXEC_OK;

        case INSTR_JNZ:
            //Si el valor del registro es distinto de cero, actualiza el PC al número de instrucción pasada por parámetro.
            uint32_t valor = *obtener_registro(registros, instr->parametros[0]);
            if (valor != 0) {
                registros->PC = (uint32_t)atoi(instr->parametros[1]);
                return EXEC_PC_MODIFICADO;
            }
            else return EXEC_OK;

        case INSTR_EXIT:
            return EXEC_EXIT;

        case INSTR_INIT_JOB:            
        case INSTR_ALLOC:
        case INSTR_FREE:             
            // Syscalls que no bloquean al Job: las resuelve el Core con el Planificador
            return EXEC_SYSCALL;    
            
        default: 
            return EXEC_ERROR;    
    }
}