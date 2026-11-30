#include "core_conexiones.h"

static int conectar_y_handshakear(char *ip, char *puerto, t_op_code mi_handshake,
                                   char *nombre_destino, t_log *logger, uint32_t *tam_pagina)
{
    int socket = conectar_a_servidor(ip, puerto);
    if (socket == -1) {
        log_error(logger, "No se pudo conectar a %s en %s:%s", nombre_destino, ip, puerto);
        return -1;
    }

    stream_send_empty(socket, mi_handshake);

    int respuesta = stream_recv_header(socket);

    t_buffer *payload = buffer_create();
    stream_recv_buffer(socket, payload);
    if (respuesta == HANDSHAKE_ok && tam_pagina != NULL) {
        if (payload->size >= sizeof(uint32_t)) buffer_unpack(payload, tam_pagina, sizeof(uint32_t));
        else *tam_pagina = 0;
    }
    buffer_destroy(payload);

    if (respuesta != HANDSHAKE_ok) {
        log_error(logger, "%s rechazo la conexion", nombre_destino);
        liberar_conexion(socket);
        return -1;
    }

    if (tam_pagina != NULL && *tam_pagina == 0) {
        log_error(logger, "%s no informo el tamaño de pagina", nombre_destino);
        liberar_conexion(socket);
        return -1;
    }

    log_debug(logger, "Conexion establecida con %s en %s:%s", nombre_destino, ip, puerto);
    log_info(logger, "## Conectado a %s exitosamente", nombre_destino);
    return socket;
}

int conectar_planificador(t_config_core *config, t_log *logger)
{
    return conectar_y_handshakear(config->ip_planificador, config->puerto_planificador,
                                  HANDSHAKE_core, "Planificador", logger, NULL);
}

int conectar_placa(t_config_core *config, t_log *logger)
{
    return conectar_y_handshakear(config->ip_placa, config->puerto_placa,
                                  HANDSHAKE_core, "Placa", logger, &config->tam_pagina);
}

void enviar_paquete_prueba(int socket, char *nombre_destino, t_log *logger)
{
    // Armo el paquete de prueba: un string + un numero.
    t_buffer *buffer = buffer_create();
    buffer_pack_string(buffer, "Hola, soy un Core");
    uint32_t valor_prueba = 42;
    buffer_pack(buffer, &valor_prueba, sizeof(valor_prueba));

    stream_send(socket, OP_MENSAJE_PRUEBA, buffer);
    buffer_destroy(buffer);

    // Espero la respuesta
    int header = stream_recv_header(socket);
    if (header != OP_RESPUESTA_PRUEBA) {
        log_warning(logger, "Respuesta inesperada de %s al paquete de prueba (header %d)", nombre_destino, header);
        stream_recv_empty(socket);
        return;
    }

    t_buffer *respuesta = buffer_create();
    stream_recv_buffer(socket, respuesta);
    char *mensaje = buffer_unpack_string(respuesta);
    log_info(logger, "Respuesta de %s al paquete de prueba: %s", nombre_destino, mensaje);
    free(mensaje);
    buffer_destroy(respuesta);
}