#include "core.h"
#include "cpu_mmu.h"

int main(int argc, char *argv[])
{
    // Chequeo que se hayan pasado el archivo de config y el identificador
    if (argc != 3) {
        fprintf(stderr, "Uso: %s <path_config> <identificador>\n", argv[0]);
        return EXIT_FAILURE;
    }
    char *path_config = argv[1];
    char *identificador = argv[2];

    // Creo el logger con nivel INFO temmporalmente, hasta que cargue el config y pueda recrearlo con el nivel correcto
    char nombre_log[64];
    snprintf(nombre_log, sizeof(nombre_log), "core_%s.log", identificador);
    t_log *logger = create_logger(nombre_log, "CORE", true, LOG_LEVEL_INFO);

    // Cargo la config
    t_config_core config;
    config_init(&config, path_config, logger, inicializar_config_core);

    // Recreo el logger con el nivel correcto del config
    log_destroy(logger);
    logger = create_logger(nombre_log, "CORE", true, log_level_from_string(config.log_level));

    // Me conecto al Planificador y a la Placa
    int socket_planificador = conectar_planificador(&config, logger);
    int socket_placa = conectar_placa(&config, logger);

    if (socket_planificador == -1 || socket_placa == -1) {
        log_error(logger, "No se pudieron establecer todas las conexiones necesarias, cierro el Core");
        if (socket_planificador != -1) liberar_conexion(socket_planificador);
        if (socket_placa != -1) liberar_conexion(socket_placa);
        destruir_config_core(&config);
        log_destroy(logger);
        return EXIT_FAILURE;
    }

    log_debug(logger, "Core %s inicializado correctamente", identificador);

    //Checkpoint 2

    uint32_t jid;
    t_registros_core registros;

    log_debug(logger, "Esperando Job del Planificador para ejecutar");

    while (recibir_job(socket_planificador, &jid, &registros, logger)) {
        log_debug(logger, "Listo para iniciar ciclo de instrucción para el Job: %u", jid);

        bool ejecutando_job = true;
        bool interrupcion_pendiente = false;   // una interrupcion que llego mientras esperaba una syscall

        // Bucle de ciclo de instrucción
        while (ejecutando_job) {
            char *linea = fetch(socket_placa, jid, registros.PC, logger);
            if (linea == NULL) {
                log_error(logger, "Error en fetch, finalizando ejecución del Job %u", jid);
                break;
            }
            // Decode
            t_instruccion *instr = decode(linea);

            // Execute 
            uint32_t pagina_fault = 0;
            t_resultado_execute resultado;
            if (instr->tipo == INSTR_FORWARD || instr->tipo == INSTR_BACKWARD || instr->tipo == INSTR_UPDATE)
                resultado = ejecutar_entrenamiento(instr, &registros, jid, socket_placa, config.tam_pagina, &pagina_fault, logger);
            else if (instr->tipo == INSTR_LOAD_BATCH || instr->tipo == INSTR_LABEL || instr->tipo == INSTR_REPORT ||
                     instr->tipo == INSTR_SAVE_CHECKPOINT || instr->tipo == INSTR_LOAD_CHECKPOINT ||
                     instr->tipo == INSTR_DELETE_CHECKPOINT)
                resultado = ejecutar_syscall_memoria(instr, &registros, jid, socket_planificador, socket_placa, config.tam_pagina, &pagina_fault, logger);    
            else
                resultado = execute(instr, &registros, jid, logger);
            
            // Log obligatorio: "## JID: <JID> - Ejecutando: <INSTRUCCION> - <PARAMETROS>" (un Page Fault se reintenta: no cuenta como ejecutada)
            if (resultado != EXEC_PAGE_FAULT) {
                char *espacio = strchr(linea, ' ');
                if (espacio != NULL)
                    log_info(logger, "## JID: %u - Ejecutando: %.*s - %s", jid, (int)(espacio - linea), linea, espacio + 1);
                else
                    log_info(logger, "## JID: %u - Ejecutando: %s", jid, linea);
            }
                
            switch (resultado){ 
                case EXEC_OK:
                    registros.PC++;
                    break;

                case EXEC_PC_MODIFICADO:
                    // No hacemos nada pues no se suma el PC si fue modificado.
                    break;

                case EXEC_SYSCALL:
                // Syscall que no libera el Core: si salio bien, el Job sigue con la proxima instruccion
                    if (ejecutar_syscall(instr, &registros, jid, &interrupcion_pendiente, socket_planificador, logger))                        registros.PC++;
                    else
                        ejecutando_job = false;
                    break;

                case EXEC_EXIT:
                    // El Job termino: se lo aviso al Planificador y salgo del ciclo
                    enviar_exit(socket_planificador, jid, &registros);
                    ejecutando_job = false; //importante esta asi para no perder memoria, sigue en el while tiene que llegar hasta destruir_instruccion mas abajo
                    break;
                
                case EXEC_BLOQUEADO:
                    // El Planificador ya tiene el contexto: suelto el Job y espero otro
                    ejecutando_job = false;
                    break;

                case EXEC_PAGE_FAULT:
                    // Devuelvo el Job con el PC sin tocar para que reintente esta instruccion
                    enviar_page_fault(socket_planificador, jid, &registros, pagina_fault);
                    ejecutando_job = false;
                    break;

                default:
                    log_error(logger, "Error ejecutando la instruccion del Job %u, corto el ciclo", jid);
                    ejecutando_job = false;
                    break;  
            }

            // Libero parámetros, struct y el string de fetch
            destruir_instruccion(instr);
            free(linea);

            // Check Interrupt: si el Job sigue en ejecucion, veo si me pidieron desalojarlo
            if (ejecutando_job && (interrupcion_pendiente || hay_interrupcion(socket_planificador, jid, logger))) {
                enviar_desalojo(socket_planificador, jid, &registros);
                ejecutando_job = false;
            }
        }
    }

    // Al terminar el programa:
    liberar_conexion(socket_planificador);
    liberar_conexion(socket_placa);
    destruir_config_core(&config);
    log_destroy(logger);
    return EXIT_SUCCESS;
}