#include "include/gestor.h"

// Requiere mutex_volumen tomado
uint32_t fat_leer(uint32_t entrada) {
    retardo_bloque();
    uint32_t valor = fat[entrada] & FAT_MASCARA;   // solo valen los 28 bits bajos
    log_info(logger, "## Acceso FAT - Entrada: %u - Valor: 0x%08X", entrada, valor);
    return valor;
}

// Requiere mutex_volumen tomado. Respeta los 4 bits altos (reservados)
void fat_escribir(uint32_t entrada, uint32_t valor) {
    retardo_bloque();
    fat[entrada] = (fat[entrada] & ~FAT_MASCARA) | (valor & FAT_MASCARA);
    log_info(logger, "## Acceso FAT - Entrada: %u - Valor: 0x%08X", entrada, valor & FAT_MASCARA);
}

// Requiere mutex_volumen tomado. Busca hasta 'cant' bloques libres en la region de datos
// y los deja en 'bloques'. Devuelve cuantos encontro.
// El retardo es por bloque de FAT recorrido; no se loguea cada entrada mirada (serian cientos
// de lineas por busqueda): los logs de "Acceso FAT" son para las entradas que se leen o escriben.
uint32_t fat_buscar_libres(uint32_t cant, uint32_t* bloques) {
    uint32_t entradas_por_bloque = storage_config.tam_bloque / sizeof(uint32_t);
    uint32_t encontrados = 0;
    for (uint32_t b = primer_bloque_datos; b < storage_config.cant_bloques && encontrados < cant; b++) {
        if (b == primer_bloque_datos || b % entradas_por_bloque == 0) retardo_bloque();
        if ((fat[b] & FAT_MASCARA) == FAT_LIBRE) bloques[encontrados++] = b;
    }
    return encontrados;
}