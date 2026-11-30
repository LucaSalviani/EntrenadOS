#include "./include/gestor.h"

uint64_t reloj_accesos = 0;   // LRU: crece con cada acceso. Protegido por mutex_memoria

uint32_t paginacion_alloc(uint32_t jid, uint32_t tamanio) {
    // Calculamos la cantidad de páginas necesarias (redondeo hacia arriba)
    uint32_t tam_pagina = placa_config.tam_pagina;
    uint32_t cant_paginas = (tamanio + tam_pagina - 1) / tam_pagina;

    pthread_mutex_lock(&mutex_memoria);

    t_job_placa* job = jobs_buscar(jid);
    if (job == NULL || !hay_espacio_en_offload(cant_paginas)) {
        pthread_mutex_unlock(&mutex_memoria);
        return DIR_LOGICA_INVALIDA;
    }
    
    uint32_t pagina_inicio = list_size(job->tabla_paginas);
    for (uint32_t i = 0; i < cant_paginas; i++) {
        t_entrada_pagina* pag = calloc(1, sizeof(t_entrada_pagina));
        pag->asignado = true;
        pag->slot_offload = reservar_slot_offload();
        list_add(job->tabla_paginas, pag);
    }

    t_asignacion* asignacion = malloc(sizeof(t_asignacion));
    asignacion->pagina_inicio = pagina_inicio;
    asignacion->cant_paginas = cant_paginas;
    asignacion->tamanio = tamanio;
    list_add(job->asignaciones, asignacion);

    pthread_mutex_unlock(&mutex_memoria);

    // Calculamos la dirección lógica base donde comienza esta asignación. 
    uint32_t dir_logica = pagina_inicio * tam_pagina;
    log_info(logger, "## JID: %u - Asignación - Dirección Lógica: %u - Tamaño: %u",
             jid, dir_logica, tamanio);
    return dir_logica;
}

// false si dir_logica no es el inicio de una asignación de ese Job
bool paginacion_free(uint32_t jid, uint32_t dir_logica) {
    uint32_t tam_pagina = placa_config.tam_pagina;

    pthread_mutex_lock(&mutex_memoria);

    // 1. Buscamos el Job
    t_job_placa* job = jobs_buscar(jid);
    if (job == NULL) {
        pthread_mutex_unlock(&mutex_memoria);
        log_error(logger, "[FREE] No se encontró el Job JID: %u", jid);
        return false;
    }

    // 2. Buscamos la asignación que empieza en esa dirección lógica
    uint32_t pagina_inicio = dir_logica / tam_pagina;
    t_asignacion* asignacion = NULL;
    int index_asignacion = -1;
    for (int i = 0; i < list_size(job->asignaciones); i++) {
        t_asignacion* asig = list_get(job->asignaciones, i);
        if (dir_logica % tam_pagina == 0 && asig->pagina_inicio == pagina_inicio) {
            asignacion = asig;
            index_asignacion = i;
            break;
        }
    }
    if (asignacion == NULL) {
        pthread_mutex_unlock(&mutex_memoria);
        log_error(logger, "[FREE] No existe ninguna asignación previa en la dir lógica %u para JID: %u",
                  dir_logica, jid);
        return false;
    }

    // 3. Calculamos cuántas páginas son
    uint32_t cant_paginas = asignacion->cant_paginas;

    // 4. Liberamos cada página: su marco (si estaba en memoria) y su slot del Offload
    for (uint32_t p = pagina_inicio; p < pagina_inicio + cant_paginas; p++) {
        t_entrada_pagina* pag = list_get(job->tabla_paginas, p);
        if (pag->presencia) liberar_marco(pag->marco);   // solo si estaba en memoria
        liberar_slot_offload(pag->slot_offload);          // siempre: el slot se reservó en el ALLOC
        pag->asignado = false;
        pag->presencia = false;
        pag->lockeado = false;
    }

    // 5. Sacamos la asignación de la lista del Job
    list_remove(job->asignaciones, index_asignacion);

    pthread_mutex_unlock(&mutex_memoria);

    log_info(logger, "## JID: %u - Liberación - Dirección Lógica: %u - Tamaño: %u",
             jid, dir_logica, asignacion->tamanio);
    free(asignacion);
    return true;
}


// Requiere mutex_memoria tomado. La van a usar también lectura y escritura.
void registrar_acceso(t_entrada_pagina* pag) {
    pag->usado = true;                    // bit U para CLOCK-M
    pag->ultimo_uso = ++reloj_accesos;    // para LRU
}

// Devuelve el marco, MARCO_PAGE_FAULT o MARCO_INVALIDO
int paginacion_obtener_marco(uint32_t jid, uint32_t nro_pagina) {
    pthread_mutex_lock(&mutex_memoria);

    t_job_placa* job = jobs_buscar(jid);
    if (job == NULL || nro_pagina >= list_size(job->tabla_paginas)) {
        pthread_mutex_unlock(&mutex_memoria);
        return MARCO_INVALIDO;
    }

    t_entrada_pagina* pag = list_get(job->tabla_paginas, nro_pagina);
    if (!pag->asignado) {                    // la página no tiene un marco asignado, liberada con FREE
        pthread_mutex_unlock(&mutex_memoria);
        log_error(logger, "## JID: %u - No se puede acceder a la página %u: no está asignada", jid, nro_pagina);
        return MARCO_INVALIDO;
    }
    if (!pag->presencia) {                   // existe, pero está en el Offload
        pthread_mutex_unlock(&mutex_memoria);
        log_info(logger, "## JID: %u - Página %u no está en memoria (Offload)", jid, nro_pagina);
        return MARCO_PAGE_FAULT;
    }

    pag->lockeado = true;                    // no puede ser víctima hasta el deslockeo, por enunciado.
    registrar_acceso(pag);
    int marco = pag->marco;

    pthread_mutex_unlock(&mutex_memoria);
    return marco;
}

bool paginacion_deslockear_pags(uint32_t jid) {
    pthread_mutex_lock(&mutex_memoria);

    t_job_placa* job = jobs_buscar(jid);
    if (job == NULL) {
        pthread_mutex_unlock(&mutex_memoria);
        return false;
    }

    for (int i = 0; i < list_size(job->tabla_paginas); i++) {
        t_entrada_pagina* pag = list_get(job->tabla_paginas, i);
        pag->lockeado = false;
    }
    
    pthread_mutex_unlock(&mutex_memoria);
    return true;
}

void *paginacion_leer(uint32_t jid, uint32_t direccion_fisica, uint32_t tamanio) {
    pthread_mutex_lock(&mutex_memoria);

    //Aplico retardo de memoria por acceder a página
    usleep(placa_config.retardo_memoria * 1000);

    //Buscamos la/s página/s para registrar el acceso: actualizar bits de reemplazo
    t_job_placa *job = jobs_buscar(jid);
    if (job != NULL) {
        uint32_t nro_marco = direccion_fisica / placa_config.tam_pagina;
        for (int i = 0; i < list_size(job->tabla_paginas); i++) {
            t_entrada_pagina *pag = list_get(job->tabla_paginas, i);
            if (pag->presencia && pag->marco == nro_marco) {
                registrar_acceso(pag);
                break;
            }
        }
    }

    //Copiamos los bytes pedidos desde el espacio de usuario y loggeamos
    void *datos = malloc(tamanio);
    if (datos == NULL) {
        log_error(logger, "No se pudo reservar memoria para la lectura");
        pthread_mutex_unlock(&mutex_memoria);
        return NULL;
    }

    memcpy(datos, memoria + direccion_fisica, tamanio);
    log_info(logger, "## JID: %u - Lectura - Dir. Física: %u - Tamaño: %u", jid, direccion_fisica, tamanio);

    pthread_mutex_unlock(&mutex_memoria);
    return datos;
}

void paginacion_escribir(uint32_t jid, uint32_t direccion_fisica, uint32_t tamanio, void *datos) {
    pthread_mutex_lock(&mutex_memoria);

    // Aplico retardo de memoria por acceder a página
    usleep(placa_config.retardo_memoria * 1000);
    
    // Bucamos la página para actualizar los bits de reemplazo (U y M)
    t_job_placa *job = jobs_buscar(jid);
    if (job != NULL) {
        uint32_t nro_marco = direccion_fisica / placa_config.tam_pagina;
        for (int i = 0; i < list_size(job->tabla_paginas); i++) {
            t_entrada_pagina *pag = list_get(job->tabla_paginas, i);
            if (pag->presencia && pag->marco == nro_marco) {
                registrar_acceso(pag);     // Usado = true, ultimo_uso = ++reloj
                pag->modificado = true;    // Bit M (Clock-M): se escribió en la página
                break;
            }
        }
    }
    // Escribimos los bytes en la memoria con memcpy y loggeamos
    memcpy(memoria + direccion_fisica, datos, tamanio);
    log_info(logger, "## JID: %u - Escritura - Dir. Física: %u - Tamaño: %u", jid, direccion_fisica, tamanio);

    pthread_mutex_unlock(&mutex_memoria);
} 

bool paginacion_cargar_pagina(uint32_t jid, uint32_t nro_pagina) {
    pthread_mutex_lock(&mutex_memoria);

    t_job_placa* job = jobs_buscar(jid);
    if (job == NULL || nro_pagina >= list_size(job->tabla_paginas)) {
        pthread_mutex_unlock(&mutex_memoria);
        return false;
    }
    t_entrada_pagina* pag = list_get(job->tabla_paginas, nro_pagina);
    if (!pag->asignado) {
        pthread_mutex_unlock(&mutex_memoria);
        return false;
    }
    if (pag->presencia) {                     // ya estaba cargada: no hay nada que hacer
        pthread_mutex_unlock(&mutex_memoria);
        return true;
    }
    
    int marco = buscar_marco_libre();
    if (marco == -1) {
        marco = elegir_victima();
        if (marco == -1) {
            pthread_mutex_unlock(&mutex_memoria);
            log_error(logger, "## JID: %u - No hay víctima posible: todos los marcos están lockeados", jid);
            return false;
        }

        uint32_t jid_victima = marcos[marco].jid;
        uint32_t pag_victima = marcos[marco].numero_pagina;
        t_entrada_pagina* victima = entrada_de_marco(marco);

        log_info(logger, "## Reemplazo - Marco: %d - JID Víctima: %u - Página Víctima: %u",
                 marco, jid_victima, pag_victima);

        if (victima->modificado) {            // si no, el slot ya tiene la versión correcta
            offload_escribir_pagina(victima->slot_offload, direccion_marco(marco));
            victima->en_offload = true;
            log_info(logger, "## JID: %u - Bajada al Offload - Página: %u", jid_victima, pag_victima);
        }
        victima->presencia = false;
    }

    void* destino = direccion_marco(marco);
    if (pag->en_offload) offload_leer_pagina(pag->slot_offload, destino);
    else memset(destino, 0, placa_config.tam_pagina);   // nunca se bajó: arranca en ceros

    ocupar_marco(marco, jid, nro_pagina);
    pag->presencia = true;
    pag->marco = marco;
    pag->modificado = false;
    registrar_acceso(pag);

    pthread_mutex_unlock(&mutex_memoria);

    log_info(logger, "## JID: %u - Subida a Memoria - Página: %u - Marco: %d", jid, nro_pagina, marco);
    return true;
}

// Requiere mutex_memoria tomado. NULL si el marco está libre
t_entrada_pagina* entrada_de_marco(uint32_t marco) {
    if (marcos[marco].libre) {
        log_info(logger, "## JID: %u - Marco: %d está libre", marcos[marco].jid, marco);
        return NULL;
    }
    t_job_placa* job = jobs_buscar(marcos[marco].jid);
    if (job == NULL) {
        log_info(logger, "## JID: %u - No se encontro job para marco: %d", marcos[marco].jid, marco);
        return NULL;
    }
    return list_get(job->tabla_paginas, marcos[marco].numero_pagina);
}