#ifndef FAT_H_
#define FAT_H_

// Ambas requieren mutex_volumen tomado
uint32_t fat_leer(uint32_t entrada);
void fat_escribir(uint32_t entrada, uint32_t valor);

// Busca hasta 'cant' bloques libres de la region de datos. Devuelve cuantos encontro
uint32_t fat_buscar_libres(uint32_t cant, uint32_t* bloques);

#endif // FAT_H_