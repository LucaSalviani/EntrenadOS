#ifndef CHECKPOINTS_H_
#define CHECKPOINTS_H_

typedef enum {
    CHK_OK,
    CHK_DIRECTORIO_LLENO,
    CHK_SIN_ESPACIO,
    CHK_NO_EXISTE,
    CHK_NOMBRE_INVALIDO
} t_resultado_checkpoint;

// Las tres requieren mutex_volumen tomado.
// checkpoint_leer devuelve el contenido completo (hay que hacer free) o NULL si no existe
// o su cadena de la FAT esta danada. El tamanio queda en *tamanio
void* checkpoint_leer(const char* nombre, uint32_t* tamanio);
t_resultado_checkpoint checkpoint_guardar(const char* nombre, const void* contenido, uint32_t tamanio);
t_resultado_checkpoint checkpoint_eliminar(const char* nombre);

#endif // CHECKPOINTS_H_