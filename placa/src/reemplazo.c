#include "./include/gestor.h"

t_algoritmo_reemplazo algoritmo;
uint32_t puntero_clock = 0;   // CLOCK-M: por qué marco va la aguja

void reemplazo_init() {
    if (strcmp(placa_config.algoritmo_reemplazo, "LRU") == 0)          algoritmo = REEMPLAZO_LRU;
    else if (strcmp(placa_config.algoritmo_reemplazo, "CLOCK-M") == 0) algoritmo = REEMPLAZO_CLOCK_M;
    else {
        log_error(logger, "Algoritmo de reemplazo desconocido: %s", placa_config.algoritmo_reemplazo);
        exit(EXIT_FAILURE);
    }
}

// LRU: la víctima es la página que hace más tiempo que no se accede (menor ultimo_uso)
int elegir_victima_lru() {
    int victima = -1;
    uint64_t menor = UINT64_MAX;
    for (uint32_t m = 0; m < cant_marcos; m++) {
        t_entrada_pagina* pag = entrada_de_marco(m);
        if (pag == NULL || pag->lockeado) continue;   // libre o lockeada: no es candidata
        if (pag->ultimo_uso < menor) {
            menor = pag->ultimo_uso;
            victima = m;
        }
    }
    return victima;
}

// CLOCK-M: primero busca (U=0, M=0) sin tocar nada.
// Después busca (U=0, M=1) poniendo U=0 en las que va salteando. Repite si hace falta.
int elegir_victima_clock_m() {
    for (int vuelta = 0; vuelta < 2; vuelta++) {
        for (uint32_t i = 0; i < cant_marcos; i++) {        // paso 1
            uint32_t m = (puntero_clock + i) % cant_marcos;
            t_entrada_pagina* pag = entrada_de_marco(m);
            if (pag == NULL || pag->lockeado) continue;
            if (!pag->usado && !pag->modificado) {
                puntero_clock = (m + 1) % cant_marcos;       // la aguja queda después de la víctima
                return m;
            }
        }
        for (uint32_t i = 0; i < cant_marcos; i++) {        // paso 2
            uint32_t m = (puntero_clock + i) % cant_marcos;
            t_entrada_pagina* pag = entrada_de_marco(m);
            if (pag == NULL || pag->lockeado) continue;
            if (!pag->usado && pag->modificado) {
                puntero_clock = (m + 1) % cant_marcos;
                return m;
            }
            pag->usado = false;                              // segunda oportunidad gastada
        }
    }
    return -1;   // todos los marcos están lockeados
}

// Requiere mutex_memoria tomado. -1 si no hay víctima posible
int elegir_victima() {
    return (algoritmo == REEMPLAZO_LRU) ? elegir_victima_lru() : elegir_victima_clock_m();
}