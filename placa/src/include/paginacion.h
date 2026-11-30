#ifndef PAGINACION_H
#define PAGINACION_H

uint32_t paginacion_alloc(uint32_t jid, uint32_t tamanio);
void liberar_marco(uint32_t marco);
void liberar_slot_offload(uint32_t slot);
bool paginacion_free(uint32_t jid, uint32_t dir_logica);
int paginacion_obtener_marco(uint32_t jid, uint32_t nro_pagina);
void registrar_acceso(t_entrada_pagina* pag);
bool paginacion_deslockear_pags(uint32_t jid);
void *paginacion_leer(uint32_t jid, uint32_t direccion_fisica, uint32_t tamanio);
void paginacion_escribir(uint32_t jid, uint32_t direccion_fisica, uint32_t tamanio, void *datos);
bool paginacion_cargar_pagina(uint32_t jid, uint32_t nro_pagina);
t_entrada_pagina* entrada_de_marco(uint32_t marco);


#endif // PAGINACION_H