#include "buffer.h"

t_buffer *buffer_create(void)
{
    t_buffer *self = malloc(sizeof(*self));
    self->size   = 0;
    self->stream = NULL;
    return self;
}

void buffer_destroy(t_buffer *self)
{
    if (self->stream != NULL) free(self->stream);
    free(self);
}

void buffer_pack(t_buffer *self, void *data, uint32_t size)
{
    self->stream = realloc(self->stream, self->size + size);  // expando el stream
    memcpy(self->stream + self->size, data, size);             // copio los datos al final
    self->size += size;                                        // actualizo el tamanio
} 

void buffer_unpack(t_buffer *self, void *dest, uint32_t size)
{
    if (self->stream == NULL || size > self->size) {
        fprintf(stderr, "[buffer_unpack] pedido de %u bytes sobre buffer de %u bytes\n", size, self->size);
        exit(EXIT_FAILURE);
    }
    memcpy(dest, self->stream, size);                          // copio los datos a dest
    self->size -= size;                                        // actualizo el tamaño
    memmove(self->stream, self->stream + size, self->size);    // muevo el stream hacia adelante

    if (self->size == 0) {                                     // buffer vacío: realloc(ptr, 0) es comportamiento indefinido
        free(self->stream);
        self->stream = NULL;
        return;
    }
    self->stream = realloc(self->stream, self->size);          // ajusto la memoria reservada
}

void buffer_pack_string(t_buffer *self, char *str)
{
    uint32_t len = (uint32_t)(strlen(str) + 1); // +1 para incluir el '\0'
    buffer_pack(self, &len, sizeof(len));        // empaqueto la longitud
    buffer_pack(self, str, len);                 // empaqueto el string
}
 
char *buffer_unpack_string(t_buffer *self)
{
    uint32_t len;
    buffer_unpack(self, &len, sizeof(len));  // desempaqueto la longitud
    char *str = malloc(len);                 // reservo memoria para el string
    buffer_unpack(self, str, len);           // desempaqueto el string
    return str;
}