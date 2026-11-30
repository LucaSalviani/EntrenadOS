#include "include/gestor.h"

// Requiere mutex_volumen tomado. Indice de la entrada ocupada con ese nombre, o -1.
// El retardo se aplica una vez por bloque del directorio que se recorre.
int directorio_buscar(const char* nombre) {
    uint32_t entradas_por_bloque = storage_config.tam_bloque / sizeof(t_entrada_directorio);
    for (uint32_t i = 0; i < cant_entradas_dir; i++) {
        if (i % entradas_por_bloque == 0) retardo_bloque();
        if (directorio[i].estado == 1 && strncmp(directorio[i].nombre, nombre, sizeof(directorio[i].nombre)) == 0)
            return i;
    }
    return -1;
}

// Requiere mutex_volumen tomado. Indice de una entrada libre, o -1 si el directorio esta lleno
int directorio_buscar_libre(void) {
    uint32_t entradas_por_bloque = storage_config.tam_bloque / sizeof(t_entrada_directorio);
    for (uint32_t i = 0; i < cant_entradas_dir; i++) {
        if (i % entradas_por_bloque == 0) retardo_bloque();
        if (directorio[i].estado == 0) return i;
    }
    return -1;
}

// Requiere mutex_volumen tomado
void directorio_escribir(int indice, const char* nombre, uint32_t tamanio, uint32_t primer_bloque) {
    retardo_bloque();   // acceso al bloque del directorio que contiene la entrada
    t_entrada_directorio* e = &directorio[indice];
    e->estado = 1;
    memset(e->nombre, 0, sizeof(e->nombre));
    strncpy(e->nombre, nombre, sizeof(e->nombre) - 1);   // deja siempre el '\0' final
    e->tamanio = tamanio;
    e->primer_bloque = primer_bloque;
}

// Requiere mutex_volumen tomado
void directorio_liberar(int indice) {
    retardo_bloque();
    directorio[indice].estado = 0;
}