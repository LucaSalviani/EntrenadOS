#ifndef MEMORIA_H
#define MEMORIA_H

void memoria_init();
void liberar_marco(uint32_t marco);
int buscar_marco_libre();
void ocupar_marco(uint32_t marco, uint32_t jid, uint32_t nro_pagina);
void* direccion_marco(uint32_t marco);

#endif // MEMORIA_H