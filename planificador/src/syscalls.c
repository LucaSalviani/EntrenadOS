#include "include/gestor.h"

// Log obligatorio de la syscall + contador para las estadisticas
static void registrar_syscall(t_core* core, uint32_t jid, char* nombre, t_log* logger) {
    log_info(logger, "## (%u) - Solicitó syscall: %s", jid, nombre);
    if (core->job != NULL) core->job->cant_syscalls++;
}

// ALLOC exitoso: anota la reserva y actualiza el maximo de memoria
static void registrar_reserva(t_jcb* job, uint32_t dir_logica, uint32_t tamanio) {
    t_reserva* reserva = malloc(sizeof(t_reserva));
    reserva->dir_logica = dir_logica;
    reserva->tamanio = tamanio;
    list_add(job->reservas, reserva);

    job->mem_actual += tamanio;
    if (job->mem_actual > job->mem_maxima) job->mem_maxima = job->mem_actual;
}

// FREE exitoso: busca la reserva por direccion y resta su tamanio
static void registrar_liberacion(t_jcb* job, uint32_t dir_logica) {
    for (int i = 0; i < list_size(job->reservas); i++) {
        t_reserva* reserva = list_get(job->reservas, i);
        if (reserva->dir_logica == dir_logica) {
            job->mem_actual -= reserva->tamanio;
            list_remove(job->reservas, i);
            free(reserva);
            return;
        }
    }
}

void manejar_init_job(t_core* core, t_buffer* buffer, t_log* logger){
    uint32_t jid;
    buffer_unpack(buffer, &jid, sizeof(uint32_t));
    char* archivo = buffer_unpack_string(buffer);
    
    registrar_syscall(core, jid, "INIT_JOB", logger);

    init_job(archivo);
    free(archivo);

    pthread_mutex_lock(&mutex_cores);
    stream_send_empty(core->socket, OP_SYSCALL_OK);
    pthread_mutex_unlock(&mutex_cores);
}

static void loguear_contexto_final(t_log* logger, uint32_t jid, t_registros_core* r) {
    log_debug(logger, "## (%u) - Contexto final: PC=%u AX=%u BX=%u CX=%u DX=%u P0=%u P1=%u P2=%u P3=%u P4=%u P5=%u E1=%u E2=%u E3=%u",
              jid, r->PC, r->AX, r->BX, r->CX, r->DX, r->P0, r->P1, r->P2, r->P3, r->P4, r->P5, r->E1, r->E2, r->E3);
}

void manejar_exit(t_core* core, t_buffer* buffer, t_log* logger){
    t_jcb* job = core->job;
    uint32_t jid;

    buffer_unpack(buffer, &jid, sizeof(uint32_t));
    buffer_unpack(buffer, &job->contexto, sizeof(t_registros_core));
    loguear_contexto_final(logger, jid, &job->contexto);

    registrar_syscall(core, jid, "EXIT", logger);
    
    pthread_mutex_lock(&mutex_cores);
    core->job = NULL;
    pthread_mutex_unlock(&mutex_cores);
    
    finalizar_job(job, "EXIT");
    registrar_core_libre(core);
}

void manejar_alloc(t_core* core, t_buffer* buffer, t_log* logger) {
    t_jcb* job = core->job;
    uint32_t jid, tamanio, dir_logica;
    buffer_unpack(buffer, &jid, sizeof(uint32_t));
    buffer_unpack(buffer, &tamanio, sizeof(uint32_t));

    registrar_syscall(core, jid, "ALLOC", logger);

    if (placa_alloc(jid, tamanio, &dir_logica)) {
        registrar_reserva(job, dir_logica, tamanio);
        t_buffer* respuesta = buffer_create();
        buffer_pack(respuesta, &dir_logica, sizeof(uint32_t));
        pthread_mutex_lock(&mutex_cores);
        stream_send(core->socket, OP_SYSCALL_OK, respuesta);
        pthread_mutex_unlock(&mutex_cores);
        buffer_destroy(respuesta);
        return;
    }

    // Sin espacio en el Offload: se avisa al Core y se finaliza el Job
    pthread_mutex_lock(&mutex_cores);
    stream_send_empty(core->socket, OP_JOB_ABORTADO);
    core->job = NULL;
    pthread_mutex_unlock(&mutex_cores);

    finalizar_job(job, "OUT_OF_MEMORY");
    registrar_core_libre(core);
}

void manejar_free(t_core* core, t_buffer* buffer, t_log* logger) {
    uint32_t jid, dir_logica;
    buffer_unpack(buffer, &jid, sizeof(uint32_t));
    buffer_unpack(buffer, &dir_logica, sizeof(uint32_t));

    registrar_syscall(core, jid, "FREE", logger);

    if (placa_free(jid, dir_logica))
        registrar_liberacion(core->job, dir_logica);
    else
        log_error(logger, "## (%u) La Placa no pudo liberar la direccion %u", jid, dir_logica);

    pthread_mutex_lock(&mutex_cores);
    stream_send_empty(core->socket, OP_SYSCALL_OK);
    pthread_mutex_unlock(&mutex_cores);
}

typedef struct {
    t_jcb* job;
    uint32_t nro_pagina;
} t_args_page_fault;

// Hilo: carga la pagina y devuelve el Job a READY
static void* hilo_page_fault(void* arg) {
    t_args_page_fault args = *(t_args_page_fault*) arg;
    free(arg);

    if (!placa_cargar_pagina(args.job->jid, args.nro_pagina))
        log_error(logger, "## (%u) La Placa no pudo cargar la pagina %u", args.job->jid, args.nro_pagina);

    desbloquear_job(args.job);
    return NULL;
}

void manejar_page_fault(t_core* core, t_buffer* buffer, t_log* logger) {
    t_jcb* job = core->job;
    uint32_t jid, nro_pagina;
    buffer_unpack(buffer, &jid, sizeof(uint32_t));
    buffer_unpack(buffer, &job->contexto, sizeof(t_registros_core));
    buffer_unpack(buffer, &nro_pagina, sizeof(uint32_t));

    log_info(logger, "## (%u) - Page Fault - Página: %u", jid, nro_pagina);
    job->cant_page_faults++;

    bloquear_job(core, job);   // BLOCKED y el Core queda libre

    t_args_page_fault* args = malloc(sizeof(t_args_page_fault));
    args->job = job;
    args->nro_pagina = nro_pagina;

    pthread_t hilo;
    if (pthread_create(&hilo, NULL, hilo_page_fault, args) != 0) {
        log_error(logger, "## (%u) No se pudo crear el hilo del Page Fault", jid);
        free(args);
        desbloquear_job(job);
        return;
    }
    pthread_detach(hilo);
}

// Lee del mensaje: [cantidad][ (dir_fisica, tamanio) x cantidad ]
static t_list* desempaquetar_tramos(t_buffer* buffer) {
    uint32_t cantidad;
    buffer_unpack(buffer, &cantidad, sizeof(uint32_t));
    t_list* tramos = list_create();
    for (uint32_t i = 0; i < cantidad; i++) {
        t_tramo* tramo = malloc(sizeof(t_tramo));
        buffer_unpack(buffer, &tramo->dir_fisica, sizeof(uint32_t));
        buffer_unpack(buffer, &tramo->tamanio, sizeof(uint32_t));
        list_add(tramos, tramo);
    }
    return tramos;
}

void manejar_load_batch(t_core* core, t_buffer* buffer, t_log* logger) {
    t_jcb* job = core->job;
    uint32_t jid, tamanio;
    buffer_unpack(buffer, &jid, sizeof(uint32_t));
    buffer_unpack(buffer, &job->contexto, sizeof(t_registros_core));
    char* archivo = buffer_unpack_string(buffer);
    buffer_unpack(buffer, &tamanio, sizeof(uint32_t));
    t_list* tramos = desempaquetar_tramos(buffer);

    registrar_syscall(core, jid, "LOAD_BATCH", logger);

    bloquear_job(core, job);
    servicio_loader_encolar(job, archivo, tamanio, tramos);
}

void manejar_label(t_core* core, t_buffer* buffer, t_log* logger) {
    t_jcb* job = core->job;
    uint32_t jid, tamanio;
    buffer_unpack(buffer, &jid, sizeof(uint32_t));
    buffer_unpack(buffer, &job->contexto, sizeof(t_registros_core));
    buffer_unpack(buffer, &tamanio, sizeof(uint32_t));
    t_list* tramos = desempaquetar_tramos(buffer);

    registrar_syscall(core, jid, "LABEL", logger);

    bloquear_job(core, job);
    servicio_labeler_encolar(job, tamanio, tramos);
}

void manejar_report(t_core* core, t_buffer* buffer, t_log* logger) {
    t_jcb* job = core->job;
    uint32_t jid, tamanio;
    buffer_unpack(buffer, &jid, sizeof(uint32_t));
    buffer_unpack(buffer, &job->contexto, sizeof(t_registros_core));
    buffer_unpack(buffer, &tamanio, sizeof(uint32_t));
    t_list* tramos = desempaquetar_tramos(buffer);

    registrar_syscall(core, jid, "REPORT", logger);

    bloquear_job(core, job);
    servicio_logger_encolar(job, tamanio, tramos);
}


// SAVE / LOAD / DELETE CHECKPOINT: el mensaje es
// [jid][contexto][nombre][tamanio][cantidad][tramos...]
// y las tres hacen lo mismo: bloquean el Job y le piden el trabajo al servicio Storage
static void manejar_checkpoint(t_core* core, t_buffer* buffer, t_log* logger,
                               char* syscall, t_operacion_checkpoint operacion) {
    t_jcb* job = core->job;
    uint32_t jid, tamanio;
    buffer_unpack(buffer, &jid, sizeof(uint32_t));
    buffer_unpack(buffer, &job->contexto, sizeof(t_registros_core));
    char* nombre = buffer_unpack_string(buffer);
    buffer_unpack(buffer, &tamanio, sizeof(uint32_t));
    t_list* tramos = desempaquetar_tramos(buffer);

    registrar_syscall(core, jid, syscall, logger);

    bloquear_job(core, job);
    servicio_storage_encolar(job, operacion, nombre, tamanio, tramos);
}

void manejar_save_checkpoint(t_core* core, t_buffer* buffer, t_log* logger) {
    manejar_checkpoint(core, buffer, logger, "SAVE_CHECKPOINT", CHECKPOINT_GUARDAR);
}

void manejar_load_checkpoint(t_core* core, t_buffer* buffer, t_log* logger) {
    manejar_checkpoint(core, buffer, logger, "LOAD_CHECKPOINT", CHECKPOINT_CARGAR);
}

void manejar_delete_checkpoint(t_core* core, t_buffer* buffer, t_log* logger) {
    manejar_checkpoint(core, buffer, logger, "DELETE_CHECKPOINT", CHECKPOINT_ELIMINAR);
}