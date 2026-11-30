#include "include/gestor.h"

t_list* cores_conectados;

void atender_core(int socket_cliente, t_log* logger) {
    t_core* core = malloc(sizeof(t_core));
    core->socket = socket_cliente;
    
    pthread_mutex_lock(&mutex_cores);
    list_add(cores_conectados, core);
    pthread_mutex_unlock(&mutex_cores);

    registrar_core_libre(core); // si hay algo READY, ya le llega

    log_info(logger, "Atendiendo peticiones del Core...");

    while (1) {
        int op = stream_recv_header(socket_cliente);
        if (op == -1){
            manejar_desconexion_core(core, logger);
            return;
        }               

        t_buffer* buffer = buffer_create();
        stream_recv_buffer(socket_cliente, buffer);
        switch (op) {
            case OP_SYS_INIT_JOB:
                manejar_init_job(core, buffer, logger);
                break;
            case OP_SYS_EXIT:
                manejar_exit(core, buffer, logger); break;
            case OP_JOB_DESALOJADO:
                manejar_job_desalojado(core, buffer);
                break;
            case OP_SYS_ALLOC:
                manejar_alloc(core, buffer, logger); break;
            case OP_SYS_FREE:
                manejar_free(core, buffer, logger); break;
            case OP_JOB_PAGE_FAULT:
                manejar_page_fault(core, buffer, logger); break;
            case OP_SYS_LOAD_BATCH:
                manejar_load_batch(core, buffer, logger); break;
            case OP_SYS_LABEL:
                manejar_label(core, buffer, logger); break;
            case OP_SYS_REPORT:
                manejar_report(core, buffer, logger); break;
            case OP_SYS_SAVE_CHECKPOINT:
                manejar_save_checkpoint(core, buffer, logger); break;
            case OP_SYS_LOAD_CHECKPOINT:
                manejar_load_checkpoint(core, buffer, logger); break;
            case OP_SYS_DELETE_CHECKPOINT:
                manejar_delete_checkpoint(core, buffer, logger); break;                
        }
        buffer_destroy(buffer);
    }
}

void registrar_core_libre(t_core* core) {
    pthread_mutex_lock(&mutex_cores);
    core->job = NULL;
    list_add(cores_libres, core);
    pthread_mutex_unlock(&mutex_cores);

    asignar_corto_plazo();
}


void manejar_desconexion_core(t_core* core, t_log* logger){
    pthread_mutex_lock(&mutex_cores);
    t_jcb* job = core->job;   // guardamos el job que estaba ejecutando el core
    core->job = NULL;         // el core ya no tiene job asignado

    list_remove_element(cores_libres, core);       // el corto plazo no lo elige mas
    list_remove_element(cores_conectados, core);   // ya no esta conectado
    pthread_mutex_unlock(&mutex_cores);

    log_info(logger, "Core desconectado (socket %d)", core->socket);

    if (job != NULL) {
        cambiar_estado(job, READY);          // pasa de EXEC a READY con el ultimo contexto guardado
        placa_deslockear_paginas(job->jid);  // el Core ya no va a deslockear: lo hacemos nosotros

        encolar_ready(job);
        asignar_corto_plazo();               // intenta asignar el job a otro core libre
    }

    liberar_conexion(core->socket);
    free(core);
}


void manejar_job_desalojado(t_core* core, t_buffer* buffer){
    t_jcb* job = core->job;
    uint32_t jid;

    buffer_unpack(buffer, &jid, sizeof(uint32_t));
    buffer_unpack(buffer, &job->contexto, sizeof(t_registros_core));
    
    log_info(logger, "## (%u) - Desalojado por fin de quantum", jid);

    cambiar_estado(job, READY);

    pthread_mutex_lock(&mutex_cola_ready);
    list_add(cola_ready, job);
    pthread_mutex_unlock(&mutex_cola_ready);
    
    registrar_core_libre(core);
}


void enviar_job_a_core(int socket_core, t_jcb* job) {
    t_buffer* buffer = buffer_create();
    buffer_pack(buffer, &job->jid, sizeof(uint32_t));
    buffer_pack(buffer, &job->contexto, sizeof(t_registros_core));
    stream_send(socket_core, OP_EJECUTAR_JOB, buffer);
    buffer_destroy(buffer);
}

void enviar_interrupcion(uint32_t jid, uint32_t rafaga) {
    pthread_mutex_lock(&mutex_cores);
    for (int i = 0; i < list_size(cores_conectados); i++) {
        t_core* core = list_get(cores_conectados, i);
        if (core->job != NULL && core->job->jid == jid && core->job->rafaga == rafaga) {
            t_buffer* buffer = buffer_create();
            buffer_pack(buffer, &jid, sizeof(uint32_t));
            stream_send(core->socket, OP_INTERRUPCION, buffer);
            buffer_destroy(buffer);
            break;
        }
    }
    pthread_mutex_unlock(&mutex_cores);
}