#ifndef OFFLOAD_H
#define OFFLOAD_H

void offload_init();
bool hay_espacio_en_offload(uint32_t cant_paginas);
int reservar_slot_offload();
void liberar_slot_offload(uint32_t slot);
void offload_leer_pagina(uint32_t slot, void* destino);
void offload_escribir_pagina(uint32_t slot, void* origen);
uint32_t offload_cant_slots_ocupados(void);
uint32_t offload_cant_slots_totales(void);

#endif // OFFLOAD_H