#ifndef DIRECTORIO_H_
#define DIRECTORIO_H_

// Requiere mutex_volumen tomado. Indice de la entrada ocupada con ese nombre, o -1
int directorio_buscar(const char* nombre);

// Requieren mutex_volumen tomado
int directorio_buscar_libre(void);   // indice de una entrada libre, o -1 si esta lleno
void directorio_escribir(int indice, const char* nombre, uint32_t tamanio, uint32_t primer_bloque);
void directorio_liberar(int indice);

#endif // DIRECTORIO_H_