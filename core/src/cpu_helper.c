#include "cpu_helper.h"
#include <poll.h>

bool recibir_job (int socket_planificador, uint32_t *jid, t_registros_core *contexto, t_log *logger) {

    // Espero hasta que llegue un Job. Cualquier otro mensaje que llegue mientras
    // el Core esta en reposo (ej: una interrupcion que llego tarde) se descarta.
    while (1) {
        // Recibo el opcode del mensaje.
        int op_code = stream_recv_header(socket_planificador);

        if (op_code == -1) {
            log_error(logger, "El Planificador se desconectó antes de recibir job");
            return false;
        }

        // Recibo el payload serializado.
        t_buffer *buffer = buffer_create();
        stream_recv_buffer(socket_planificador, buffer);

        if (op_code == OP_EJECUTAR_JOB) {

            // Desempaqueto, primero jid luego contexto.
            buffer_unpack(buffer, jid, sizeof(uint32_t));
            buffer_unpack(buffer, contexto, sizeof(t_registros_core));

            // Libero memoria del buffer y loggeo
            buffer_destroy(buffer);
            log_debug(logger, "## Job recibido: JID=%u | PC inicial=%u", *jid, contexto->PC);
            return true;
        }

        // Por si me llegan interrupciones tardias
        log_debug(logger, "Mensaje descartado mientras esperaba un Job (header %d)", op_code);
        buffer_destroy(buffer);
    }
}

//Es la funcion que arma y manda el mensaje de EXIT es la contraparte de recibir_job
void enviar_exit(int socket_planificador, uint32_t jid, t_registros_core *registros) {
    // Armo el pedido en el mismo orden que lo desempaqueta el Planificador: JID y despues contexto
    t_buffer *buffer = buffer_create();
    buffer_pack(buffer, &jid, sizeof(uint32_t));
    buffer_pack(buffer, registros, sizeof(t_registros_core));

    stream_send(socket_planificador, OP_SYS_EXIT, buffer);
    buffer_destroy(buffer);
}

bool hay_interrupcion(int socket_planificador, uint32_t jid, t_log *logger) {
    struct pollfd pfd = { .fd = socket_planificador, .events = POLLIN };

    // poll con timeout 0: pregunta "hay algo para leer?" sin quedarse esperando.
    // Se repite mientras haya mensajes, por si llegaron varios juntos.
    while (poll(&pfd, 1, 0) > 0 && (pfd.revents & POLLIN)) {
        int op_code = stream_recv_header(socket_planificador);
        if (op_code == -1) {
            log_error(logger, "Se perdio la conexion con el Planificador");
            return false;
        }

        t_buffer *buffer = buffer_create();
        stream_recv_buffer(socket_planificador, buffer);

        if (op_code == OP_INTERRUPCION) {
            uint32_t jid_interrumpido;
            buffer_unpack(buffer, &jid_interrumpido, sizeof(uint32_t));
            buffer_destroy(buffer);

            if (jid_interrumpido == jid) {
                log_info(logger, "## Interrupción recibida");
                return true;
            }
            // Era una interrupcion para otro Job (vieja): se ignora
            continue;
        }

        // Cualquier otro mensaje no se esperaba en este momento: se descarta
        buffer_destroy(buffer);
    }
    return false;
}

void enviar_desalojo(int socket_planificador, uint32_t jid, t_registros_core *registros) {
    // Mismo orden que el EXIT: JID y despues contexto
    t_buffer *buffer = buffer_create();
    buffer_pack(buffer, &jid, sizeof(uint32_t));
    buffer_pack(buffer, registros, sizeof(t_registros_core));

    stream_send(socket_planificador, OP_JOB_DESALOJADO, buffer);
    buffer_destroy(buffer);
}

int esperar_respuesta_syscall(int socket_planificador, uint32_t jid, bool *interrupcion_pendiente, t_buffer **respuesta, t_log *logger) {
    while (1) {
        int op_code = stream_recv_header(socket_planificador);
        if (op_code == -1) {
            log_error(logger, "Se perdio la conexion con el Planificador");
            return -1;
        }

        t_buffer *buffer = buffer_create();
        stream_recv_buffer(socket_planificador, buffer);

        if (op_code == OP_SYSCALL_OK || op_code == OP_JOB_ABORTADO) {
            if (respuesta != NULL) *respuesta = buffer;
            else buffer_destroy(buffer);
            return op_code;
        }

        // Una interrupcion puede llegar mientras espero: la guardo para el Check Interrupt
        if (op_code == OP_INTERRUPCION) {
            uint32_t jid_interrumpido;
            buffer_unpack(buffer, &jid_interrumpido, sizeof(uint32_t));
            if (jid_interrumpido == jid && !*interrupcion_pendiente) {
                log_info(logger, "## Interrupción recibida");
                *interrupcion_pendiente = true;
            }
        }
        buffer_destroy(buffer);
    }
}

bool ejecutar_syscall(t_instruccion *instr, t_registros_core *registros, uint32_t jid, bool *interrupcion_pendiente, int socket_planificador, t_log *logger){    switch (instr->tipo) {
        case INSTR_INIT_JOB: {
            // Pedido: JID y nombre del archivo de pseudocodigo
            t_buffer *buffer = buffer_create();
            buffer_pack(buffer, &jid, sizeof(uint32_t));
            buffer_pack_string(buffer, instr->parametros[0]);
            stream_send(socket_planificador, OP_SYS_INIT_JOB, buffer);
            buffer_destroy(buffer);

            int op = esperar_respuesta_syscall(socket_planificador, jid, interrupcion_pendiente, NULL, logger);
            return op == OP_SYSCALL_OK;
        }
        
        case INSTR_ALLOC: {
            // Pedido: JID y tamanio (puede ser un numero o un registro)
            uint32_t tamanio = leer_valor(registros, instr->parametros[1]);
            t_buffer *buffer = buffer_create();
            buffer_pack(buffer, &jid, sizeof(uint32_t));
            buffer_pack(buffer, &tamanio, sizeof(uint32_t));
            stream_send(socket_planificador, OP_SYS_ALLOC, buffer);
            buffer_destroy(buffer);

            t_buffer *respuesta = NULL;
            int op = esperar_respuesta_syscall(socket_planificador, jid, interrupcion_pendiente, &respuesta, logger);
            if (op != OP_SYSCALL_OK) {   // OP_JOB_ABORTADO (sin memoria) o conexion perdida
                if (respuesta != NULL) buffer_destroy(respuesta);
                return false;
            }
            // El Planificador responde la direccion logica: la guardo en el registro del parametro 0
            uint32_t dir_logica;
            buffer_unpack(respuesta, &dir_logica, sizeof(uint32_t));
            buffer_destroy(respuesta);
            uint32_t *reg = obtener_registro(registros, instr->parametros[0]);
            if (reg != NULL) *reg = dir_logica;
            return true;
        }

        case INSTR_FREE: {
            // Pedido: JID y direccion logica (el valor que tiene el registro)
            uint32_t dir_logica = leer_valor(registros, instr->parametros[0]);
            t_buffer *buffer = buffer_create();
            buffer_pack(buffer, &jid, sizeof(uint32_t));
            buffer_pack(buffer, &dir_logica, sizeof(uint32_t));
            stream_send(socket_planificador, OP_SYS_FREE, buffer);
            buffer_destroy(buffer);

            int op = esperar_respuesta_syscall(socket_planificador, jid, interrupcion_pendiente, NULL, logger);
            return op == OP_SYSCALL_OK;
        }
        default:
            return true;
    }
}

void enviar_page_fault(int socket_planificador, uint32_t jid, t_registros_core *registros, uint32_t nro_pagina) {
    t_buffer *buffer = buffer_create();
    buffer_pack(buffer, &jid, sizeof(uint32_t));
    buffer_pack(buffer, registros, sizeof(t_registros_core));
    buffer_pack(buffer, &nro_pagina, sizeof(uint32_t));
    stream_send(socket_planificador, OP_JOB_PAGE_FAULT, buffer);
    buffer_destroy(buffer);
}