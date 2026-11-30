#include "include/gestor.h"

t_jcb* jcb_create(uint32_t jid, char* path) {
    t_jcb* job = malloc(sizeof(t_jcb));
    if (job == NULL) return NULL;

    job->jid = jid;
    job->path = strdup(path);          // el campo path hay que sumarlo al t_jcb
    job->estado = NEW;
    job->t_creacion = ahora_ms();
    job->t_entrada_estado = job->t_creacion;
    job->t_en_new = 0;
    job->t_en_ready = 0;
    job->cant_syscalls = 0;
    job->cant_page_faults = 0;
    job->cant_ready_exec = 0;
    job->mem_actual = 0;
    job->mem_maxima = 0;
    job->reservas = list_create();
    job->rafaga = 0;                    // RR: se incrementa cada vez que entra a un Core
    memset(&job->contexto, 0, sizeof(t_registros_core));   // todos los registros en 0
    job->estimacion = planificador_config.estimacion_inicial;
    return job;
}

void jcb_destroy(t_jcb* job) {
    free(job->path);
    list_destroy_and_destroy_elements(job->reservas, free);
    free(job);
}

uint32_t siguiente_jid(void) {
    pthread_mutex_lock(&mutex_jid);
    uint32_t jid = proximo_jid++;      // arranca en 0: el Job inicial es el JID 0
    pthread_mutex_unlock(&mutex_jid);
    return jid;
}


void cambiar_estado(t_jcb* job, t_estado_job nuevo_estado) {
    log_info(logger, "## (%u) Pasa del estado %s al estado %s",
             job->jid, nombre_estado(job->estado), nombre_estado(nuevo_estado));
    
    // Estadisticas: se suma el tiempo que estuvo en el estado que deja
    unsigned long ahora = ahora_ms();
    if (job->estado == NEW)   job->t_en_new   += ahora - job->t_entrada_estado;
    if (job->estado == READY) job->t_en_ready += ahora - job->t_entrada_estado;
    if (job->estado == READY && nuevo_estado == EXEC) job->cant_ready_exec++;

    // HRRN: al salir de EXEC se conoce la ráfaga real y se estima la próxima
    //   S(n+1) = alfa * real(n) + (1 - alfa) * S(n)
    if (job->estado == EXEC && nuevo_estado != EXEC) {
        double real = ahora - job->t_entrada_estado;
        double alfa = planificador_config.hrrn_alfa;
        job->estimacion = alfa * real + (1 - alfa) * job->estimacion;
    }

    job->t_entrada_estado = ahora;

    job->estado = nuevo_estado;
}


char* nombre_estado(t_estado_job estado) {
    switch (estado) {
        case NEW: return "NEW";
        case READY: return "READY";
        case EXEC: return "EXEC";
        case BLOCKED: return "BLOCKED";
        case EXIT: return "EXIT";
        default: return "DESCONOCIDO";
    }
}

unsigned long ahora_ms(void) {
    struct timespec t;
    clock_gettime(CLOCK_MONOTONIC, &t);
    return t.tv_sec * 1000UL + t.tv_nsec / 1000000UL;
}