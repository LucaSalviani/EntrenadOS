#include "include/gestor.h"

void iniciar_servidor_storage(t_config_storage* config, t_log* logger) {
    int socket_servidor = iniciar_servidor(NULL, config->puerto_escucha);
    if (socket_servidor == -1) {
        log_error(logger, "Fallo al iniciar el servidor en el puerto %s", config->puerto_escucha);
        return;
    }
    log_info(logger, "Servidor Storage iniciado en el puerto %s", config->puerto_escucha);

    while (1) {
        int socket_cliente = esperar_cliente(socket_servidor);
        if (socket_cliente == -1) continue;

        t_args_cliente* args = malloc(sizeof(t_args_cliente));
        args->socket_cliente = socket_cliente;
        args->logger = logger;

        pthread_t hilo;
        if (pthread_create(&hilo, NULL, atender_cliente_storage, args) != 0) {
            log_error(logger, "No se pudo crear el hilo para el cliente");
            free(args);
            liberar_conexion(socket_cliente);
            continue;
        }
        pthread_detach(hilo);
    }
}

void* atender_cliente_storage(void* void_args) {
    t_args_cliente* args = void_args;
    int socket_cliente = args->socket_cliente;
    t_log* logger = args->logger;
    free(args);

    int header = stream_recv_header(socket_cliente);
    if (header == -1) {
        liberar_conexion(socket_cliente);
        return NULL;
    }
    stream_recv_empty(socket_cliente);

    if (header == HANDSHAKE_planificador) {
        log_info(logger, "## Módulo: Planificador");   // log obligatorio
        stream_send_empty(socket_cliente, HANDSHAKE_ok);
        atender_planificador(socket_cliente, logger);
    } else {
        log_error(logger, "Handshake inválido o no reconocido: %d", header);
        stream_send_empty(socket_cliente, HANDSHAKE_error);
        liberar_conexion(socket_cliente);
    }
    return NULL;
}

void atender_planificador(int socket_cliente, t_log* logger) {
    while (1) {
        int op = stream_recv_header(socket_cliente);
        if (op == -1) {
            log_warning(logger, "Se desconecto el Planificador");
            break;
        }

        t_buffer* buffer = buffer_create();
        stream_recv_buffer(socket_cliente, buffer);

        switch (op) {
            case OP_GUARDAR_CHECKPOINT:  
                atender_guardar(socket_cliente, buffer);  break;
            
            case OP_CARGAR_CHECKPOINT:   
                atender_cargar(socket_cliente, buffer);   break;

            case OP_ELIMINAR_CHECKPOINT: 
                atender_eliminar(socket_cliente, buffer); break;
            default:
                // Responder error en vez de no responder: si no, el Planificador queda esperando para siempre
                log_warning(logger, "Operacion todavia no implementada: %d", op);
                stream_send_empty(socket_cliente, OP_STORAGE_ERROR);
        }
        buffer_destroy(buffer);
    }
    liberar_conexion(socket_cliente);
}

void atender_guardar(int socket, t_buffer* buffer) {
    char* nombre = buffer_unpack_string(buffer);
    uint32_t tamanio;

    // Pedido mal armado: se responde error en vez de dejar que buffer_unpack corte el Storage
    if (buffer->size < sizeof(uint32_t)) {
        log_error(logger, "Guardar %s: pedido incompleto (falta el tamaño)", nombre);
        stream_send_empty(socket, OP_STORAGE_ERROR);
        free(nombre);
        return;
    }
    buffer_unpack(buffer, &tamanio, sizeof(uint32_t));

    if (buffer->size < tamanio) {
        log_error(logger, "Guardar %s: pedido incompleto (dice %u bytes y trae %u)", nombre, tamanio, buffer->size);
        stream_send_empty(socket, OP_STORAGE_ERROR);
        free(nombre);
        return;
    }

    void* contenido = malloc(tamanio > 0 ? tamanio : 1);
    if (tamanio > 0) buffer_unpack(buffer, contenido, tamanio);   // con 0 bytes, buffer_unpack corta el programa

    pthread_mutex_lock(&mutex_volumen);
    t_resultado_checkpoint resultado = checkpoint_guardar(nombre, contenido, tamanio);
    pthread_mutex_unlock(&mutex_volumen);

    stream_send_empty(socket, resultado == CHK_OK ? OP_STORAGE_OK : OP_STORAGE_ERROR);

    free(contenido);
    free(nombre);
}

void atender_cargar(int socket, t_buffer* buffer) {
    char* nombre = buffer_unpack_string(buffer);
    log_info(logger, "## Solicitud Cargar Checkpoint: %s", nombre);

    uint32_t tamanio = 0;
    pthread_mutex_lock(&mutex_volumen);
    void* contenido = checkpoint_leer(nombre, &tamanio);
    pthread_mutex_unlock(&mutex_volumen);

    if (contenido == NULL) {
        log_warning(logger, "No se pudo cargar el Checkpoint %s", nombre);
        stream_send_empty(socket, OP_STORAGE_ERROR);
        free(nombre);
        return;
    }

    t_buffer* respuesta = buffer_create();
    buffer_pack(respuesta, &tamanio, sizeof(uint32_t));
    if (tamanio > 0) buffer_pack(respuesta, contenido, tamanio);
    stream_send(socket, OP_STORAGE_OK, respuesta);
    buffer_destroy(respuesta);

    log_info(logger, "## Carga Checkpoint: %s - Tamaño: %u completada", nombre, tamanio);
    free(contenido);
    free(nombre);
}

void atender_eliminar(int socket, t_buffer* buffer) {
    char* nombre = buffer_unpack_string(buffer);

    pthread_mutex_lock(&mutex_volumen);
    t_resultado_checkpoint resultado = checkpoint_eliminar(nombre);
    pthread_mutex_unlock(&mutex_volumen);

    stream_send_empty(socket, resultado == CHK_OK ? OP_STORAGE_OK : OP_STORAGE_ERROR);
    free(nombre);
}