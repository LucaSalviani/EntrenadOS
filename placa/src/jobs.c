#include "./include/gestor.h"

t_dictionary* jobs;   // clave: jid como string -> t_job_placa*

void jobs_init() {
    jobs = dictionary_create();
}

// El diccionario de las commons usa claves string: convertimos el jid.
// dictionary_put copia la clave, así que alcanza con un buffer local (no hay que hacer free).
void clave_de(uint32_t jid, char clave[12]) {
    snprintf(clave, 12, "%u", jid);
}

bool jobs_crear(uint32_t jid, char* nombre_archivo) {
    // 1. Cargamos la memoria de instrucciones para este Job
    // Leer el archivo es E/S de disco: se hace FUERA del mutex para no frenar a los demás
    t_list* instrucciones = instrucciones_cargar(nombre_archivo);
    if (instrucciones == NULL) {
        log_error(logger, "## JID: %u - No se pudo abrir el archivo %s", jid, nombre_archivo);
        return false;
    }

    // 2. Creamos la estructura administrativa del Job
    t_job_placa* job = malloc(sizeof(t_job_placa));
    job->jid = jid;
    job->instrucciones = instrucciones;
    job->tabla_paginas = list_create();   // vacía: paginación bajo demanda
    job->asignaciones = list_create();

    // 3. Guardamos el Job en la colección protegiendo con mutex
    char clave[12];
    clave_de(jid, clave);
    pthread_mutex_lock(&mutex_memoria);
    dictionary_put(jobs, clave, job);
    pthread_mutex_unlock(&mutex_memoria);

    log_info(logger, "## JID: %u - Job Creado", jid); 
    return true;
}


// Requiere mutex_memoria tomado (lo van a usar paginación y reemplazo)
t_job_placa* jobs_buscar(uint32_t jid) {
    char clave[12];                     //Creamos el espacio para la clave 
    clave_de(jid, clave);               //Transformamos el jid a string para usarlo como clave en el diccionario
    t_job_placa* job = dictionary_get(jobs, clave); //Devolvemos el job correspondiente al jid, o NULL si no existe
    if (job == NULL) log_warning(logger, "## JID: %u - Job no encontrado", jid);
    return job;
}

// Devuelve una COPIA de la instrucción (hay que hacerle free), o NULL si no existe
char* jobs_obtener_instruccion(uint32_t jid, uint32_t pc) {
    char* instruccion = NULL;

    pthread_mutex_lock(&mutex_memoria);
    t_job_placa* job = jobs_buscar(jid);
    if (job != NULL) {
        char* linea = instrucciones_obtener(job->instrucciones, pc);
        if (linea != NULL) instruccion = strdup(linea);
    }
    pthread_mutex_unlock(&mutex_memoria);

    return instruccion;
}

void jobs_finalizar(uint32_t jid) {
    char clave[12];
    clave_de(jid, clave);

    pthread_mutex_lock(&mutex_memoria);
    t_job_placa* job = dictionary_remove(jobs, clave);

    if (job == NULL) {
        pthread_mutex_unlock(&mutex_memoria);
        log_warning(logger, "## JID: %u - Job no encontrado al finalizar", jid);
        return;
    }
    
    // Libero RAM y Offload
    for (int i = 0; i < list_size(job->tabla_paginas); i++) {
        t_entrada_pagina* pag = list_get(job->tabla_paginas, i);
        if (pag != NULL && pag->asignado) {
            // Si la página estaba cargada en memoria, liberamos el marco físico
            if (pag->presencia) {
                liberar_marco(pag->marco);
            }
            // Siempre liberamos su slot en el Offload
            liberar_slot_offload(pag->slot_offload);
        }
    }
    pthread_mutex_unlock(&mutex_memoria);

    //Destrucción de estructuras administrativas
    instrucciones_destruir(job->instrucciones);
    list_destroy_and_destroy_elements(job->tabla_paginas, free);
    list_destroy_and_destroy_elements(job->asignaciones, free);
    free(job);
    log_info(logger, "## JID: %u - Finalización de Job completada", jid);
}