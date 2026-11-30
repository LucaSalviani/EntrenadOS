#ifndef REEMPLAZO_H
#define REEMPLAZO_H


typedef enum { REEMPLAZO_LRU, REEMPLAZO_CLOCK_M } t_algoritmo_reemplazo;

void reemplazo_init();
int elegir_victima();
int elegir_victima_lru();
int elegir_victima_clock_m();

#endif // REEMPLAZO_H