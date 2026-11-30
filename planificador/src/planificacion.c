#include "include/gestor.h"

void iniciar_planificador() {
    cola_new = list_create();
    cola_ready = list_create();
    cores_libres = list_create();
    cores_conectados = list_create();

    pthread_mutex_init(&mutex_cola_new, NULL);
    pthread_mutex_init(&mutex_cola_ready, NULL);
    pthread_mutex_init(&mutex_cores, NULL);
    pthread_mutex_init(&mutex_jid, NULL);
    pthread_mutex_init(&mutex_placa, NULL);
    pthread_mutex_init(&mutex_storage, NULL);

    cupos_disponibles = planificador_config.grado_multiprogramacion;

    parsear_algoritmo(planificador_config.algoritmo_planificacion);

    proximo_jid = 0; // Inicializamos el JID en 0
    iniciar_servicios();
}


t_jcb* init_job(char* path_job_inicial) {
   t_jcb* job = jcb_create(siguiente_jid(), path_job_inicial); //NEW, contexto en 0, proximo JID empieza en 0

   log_info(logger, "## (%u) Se crea el Job - Estado: NEW", job->jid);
   placa_crear_job(job->jid, path_job_inicial);

   pthread_mutex_lock(&mutex_cola_new);
   list_add(cola_new, job);
   pthread_mutex_unlock(&mutex_cola_new);
   
   planificador_largo_plazo();
   return job;
}


void planificador_largo_plazo(){
    pthread_mutex_lock(&mutex_cola_new);
    while(cupos_disponibles > 0 && !list_is_empty(cola_new)){
        t_jcb* job = list_remove(cola_new,0);
        cupos_disponibles--;
        cambiar_estado(job, READY);

        pthread_mutex_lock(&mutex_cola_ready);
        list_add(cola_ready, job);
        pthread_mutex_unlock(&mutex_cola_ready);
    }
    pthread_mutex_unlock(&mutex_cola_new);
    
    asignar_corto_plazo();
}


void asignar_corto_plazo(){
    pthread_mutex_lock(&mutex_cola_ready);
    pthread_mutex_lock(&mutex_cores);
    
    while(!list_is_empty(cores_libres)){
        t_jcb* job = seleccionar_siguiente_ready(cola_ready);
        
        if(job == NULL) break; // No hay jobs en READY

        t_core* core = list_remove(cores_libres, 0);
        core->job = job;
        job->rafaga++;
        cambiar_estado(job, EXEC);
        iniciar_quantum(job);
        enviar_job_a_core(core->socket, job);
    }
    pthread_mutex_unlock(&mutex_cores);
    pthread_mutex_unlock(&mutex_cola_ready);
}


void finalizar_job(t_jcb* job, char* motivo){
    cambiar_estado(job, EXIT);
    placa_finalizar_job(job->jid);

    log_info(logger, "## (%u) finalizó su ejecución con motivo de %s. Estadísticas: "
                     "Tiempo total: %lu ms - Espera en READY: %lu ms - Ingreso (NEW): %lu ms - "
                     "Memoria máxima: %u bytes - Syscalls: %u - Page Faults: %u - READY->EXEC: %u",
             job->jid, motivo, ahora_ms() - job->t_creacion, job->t_en_ready, job->t_en_new,
             job->mem_maxima, job->cant_syscalls, job->cant_page_faults, job->cant_ready_exec);

    pthread_mutex_lock(&mutex_cola_new);
    cupos_disponibles++;
    pthread_mutex_unlock(&mutex_cola_new);

    jcb_destroy(job);
    planificador_largo_plazo();
}

void encolar_ready(t_jcb* job){
    pthread_mutex_lock(&mutex_cola_ready);
    list_add(cola_ready, job);
    pthread_mutex_unlock(&mutex_cola_ready);
}

// El Job deja el Core y queda BLOCKED. El Core queda libre para otro Job.
// Antes de llamar: el contexto que devolvio el Core ya tiene que estar guardado en job->contexto.
void bloquear_job(t_core* core, t_jcb* job) {
    cambiar_estado(job, BLOCKED);
    registrar_core_libre(core);   // pone core->job en NULL y dispara el corto plazo
}

// Lo que el Job esperaba termino: vuelve a READY y se intenta asignar un Core.
void desbloquear_job(t_jcb* job) {
    cambiar_estado(job, READY);
    encolar_ready(job);
    asignar_corto_plazo();
}