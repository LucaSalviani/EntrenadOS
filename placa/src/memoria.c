#include "./include/gestor.h"

void* memoria;
t_marco* marcos;
uint32_t cant_marcos;
pthread_mutex_t mutex_memoria;   // protege memoria, marcos, tablas de páginas y el diccionario de jobs

void memoria_init(){
    memoria = calloc(1, placa_config.tam_memoria);   // calloc: arranca en ceros
    if (memoria == NULL) {
        log_error(logger, "No se pudo reservar la memoria de usuario");
        exit(EXIT_FAILURE);
    }

    cant_marcos = placa_config.tam_memoria / placa_config.tam_pagina;
    marcos = malloc(sizeof(t_marco) * cant_marcos);
    for (uint32_t i = 0; i < cant_marcos; i++) {
        marcos[i].libre = true;   // paginación bajo demanda: nadie tiene marcos al empezar
    }

    pthread_mutex_init(&mutex_memoria, NULL);

    log_debug(logger, "Memoria: %u bytes en %u marcos de %u bytes",
              placa_config.tam_memoria, cant_marcos, placa_config.tam_pagina);
}

void liberar_marco(uint32_t marco) {
    marcos[marco].libre = true;
}

// Requiere mutex_memoria tomado. -1 si no hay marcos libres
int buscar_marco_libre() {
    for (uint32_t m = 0; m < cant_marcos; m++) {
        if (marcos[m].libre) return m;
    }
    return -1;
}

// Requiere mutex_memoria tomado
void ocupar_marco(uint32_t marco, uint32_t jid, uint32_t nro_pagina) {
    marcos[marco].libre = false;
    marcos[marco].jid = jid;
    marcos[marco].numero_pagina = nro_pagina;
}

// Dónde empieza el marco dentro de la memoria de usuario
void* direccion_marco(uint32_t marco) {
    return (char*)memoria + marco * placa_config.tam_pagina;
}