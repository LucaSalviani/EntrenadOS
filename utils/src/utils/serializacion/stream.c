#include "stream.h"

// -----------------------------------------------------------------------
// Funciones privadas - solo para uso interno de stream.c
// -----------------------------------------------------------------------

// Envia `size` bytes desde `data` por el socket, chequea errores
static void __send_raw(int socket, void *data, uint32_t size)
{
    ssize_t bytes = send(socket, data, size, 0);
    if (bytes == -1)
        fprintf(stderr, "[stream] send: %s\n", strerror(errno));
}

// Arma el paquete [ header : uint8_t ][ size : uint32_t ][ payload : size bytes ] y lo envia
static void __send_packet(int socket, t_op_code header, t_buffer *buffer)
{
    uint8_t  h     = (uint8_t)header;              // convierto el op_code a 1 byte
    uint32_t size  = buffer->size;                 // tamanio del payload
    uint32_t total = sizeof(h) + sizeof(size) + size; // tamaño total del paquete

    void *packet = malloc(total);                  // reservo memoria para el paquete completo
    uint32_t offset = 0;

    memcpy(packet + offset, &h,    sizeof(h));    offset += sizeof(h);    // copio el header
    memcpy(packet + offset, &size, sizeof(size)); offset += sizeof(size); // copio el size
    if (size > 0)
        memcpy(packet + offset, buffer->stream, size);                    // copio el payload

    __send_raw(socket, packet, total);             // envio el paquete completo
    free(packet);                                  // libero la memoria
}

// ---------------------------------------------------------------------------
// Publicas - Envio
// ---------------------------------------------------------------------------

void stream_send(int socket, t_op_code header, t_buffer *buffer)
{
    __send_packet(socket, header, buffer);
}

void stream_send_empty(int socket, t_op_code header)
{
    t_buffer *empty = buffer_create();
    __send_packet(socket, header, empty);
    buffer_destroy(empty);
}

// ---------------------------------------------------------------------------
// Publicas - Recepcion
// ---------------------------------------------------------------------------

int stream_recv_header(int socket)
{
    uint8_t header;
    ssize_t bytes = recv(socket, &header, sizeof(header), MSG_WAITALL);
    if (bytes <= 0) {
        if (bytes == 0)
            fprintf(stderr, "[stream] conexion cerrada por el otro extremo\n");
        else
            fprintf(stderr, "[stream] recv header: %s\n", strerror(errno));
        return -1;
    }
    return (int)header;
}

void stream_recv_buffer(int socket, t_buffer *dest)
{
    // Recibo el tamaño del payload
    ssize_t bytes = recv(socket, &dest->size, sizeof(dest->size), MSG_WAITALL);
    if (bytes <= 0) {
        fprintf(stderr, "[stream] recv size: %s\n", strerror(errno));
        dest->size = 0;
        return;
    }
    if (dest->size == 0) return; // mensaje sin payload

    // Recibo el payload
    dest->stream = malloc(dest->size);
    bytes = recv(socket, dest->stream, dest->size, MSG_WAITALL);
    if (bytes <= 0) {
        fprintf(stderr, "[stream] recv payload: %s\n", strerror(errno));
        free(dest->stream);
        dest->stream = NULL;
        dest->size   = 0;
    }
}

void stream_recv_empty(int socket)
{
    t_buffer *tmp = buffer_create();
    stream_recv_buffer(socket, tmp);
    buffer_destroy(tmp);
}