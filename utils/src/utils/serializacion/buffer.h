#ifndef BUFFER_H_
#define BUFFER_H_

#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

// Estructura utilizada para guardar la informacion a enviar por sockets
typedef struct {
    uint32_t size;
    void *stream;
} t_buffer;

/**
 * @brief Crea un buffer vacio listo para empaquetar.
 */
t_buffer *buffer_create(void);

/**
 * @brief Libera el buffer y su stream interno.
 */
void buffer_destroy(t_buffer *self);

/**
 * @brief Agrega `size` bytes desde `data` al final del buffer.
 *
 * @example buffer_pack(buf, &miUint, sizeof(uint32_t));
 */
void buffer_pack(t_buffer *self, void *data, uint32_t size);

/**
 * @brief Extrae `size` bytes desde el inicio del buffer hacia `dest`.
 *        El stream avanza (los bytes consumidos se eliminan).
 *
 * @example buffer_unpack(buf, &miUint, sizeof(uint32_t));
 */
void buffer_unpack(t_buffer *self, void *dest, uint32_t size);

/**
 * @brief Empaqueta un string: longitud (uint32_t) + bytes del string (incluyendo el '\0').
 *
 * @example buffer_pack_string(buf, "hola");
 */
void buffer_pack_string(t_buffer *self, char *str);

/**
 * @brief Desempaqueta un string. El llamador debe liberar la memoria.
 *
 * @example char *s = buffer_unpack_string(buf); ... free(s);
 */
char *buffer_unpack_string(t_buffer *self);

#endif // BUFFER_H_