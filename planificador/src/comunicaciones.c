#include "include/gestor.h"

void iniciar_servidor_planificador(t_config_planificador* config, t_log* logger) {
    
    //Inicio el servidor
    int socket_servidor = iniciar_servidor(NULL, config->puerto_escucha);
    if (socket_servidor == -1) {
        log_error(logger, "Fallo al iniciar el servidor en el puerto %s", config->puerto_escucha);
        return;
    }

    log_info(logger, "Servidor Planificador iniciado en el puerto %s", config->puerto_escucha);

    //Escucha activa a nuevas conexiones 
    while (1) {
        int socket_cliente = esperar_cliente(socket_servidor);

        if(socket_cliente != -1) {
            log_info(logger, "Nueva conexion entrante en el socket %d", socket_cliente);
        }

        //Creo el hilo para atender la nueva conexion
        t_args_cliente* args = malloc(sizeof(t_args_cliente));
        args->socket_cliente = socket_cliente;
        args->logger = logger;

        pthread_t hilo_cliente;
        int resultado = pthread_create(&hilo_cliente, NULL, atender_cliente_planificador, args);
        if (resultado != 0) {
            log_error(logger, "No se pudo crear el hilo para el cliente.");
            free(args);
            liberar_conexion(socket_cliente);
            continue;
        }
        pthread_detach(hilo_cliente);
    }
}

void* atender_cliente_planificador (void* void_args) {
    t_args_cliente *args = (t_args_cliente *) void_args;
    int socket_cliente = args->socket_cliente;
    t_log* logger = args->logger;
    free(args);

    //Recibimos el handshake inicial
    int header = stream_recv_header(socket_cliente);
    if (header == -1) {
        log_warning(logger, "El cliente se desconecto antes de enviar el handshake.");
        liberar_conexion(socket_cliente);
        return NULL;
    }
    stream_recv_empty(socket_cliente);

    //Evaluamos qué modulo se conectó.
    switch (header) {
        case HANDSHAKE_core:
            log_info(logger, "## Módulo: CORE");
            stream_send_empty(socket_cliente, HANDSHAKE_ok);
            atender_core(socket_cliente, logger);
            break;

        default:
            log_error(logger, "Handshake inválido o no reconocido: %d", header);
            stream_send_empty(socket_cliente, HANDSHAKE_error);
            liberar_conexion(socket_cliente);
            break;
    }

    return NULL;
}


int conectar_a_modulo(char* ip, char* puerto, char* nombre_modulo, t_log* logger){

    int socket_modulo = conectar_a_servidor(ip, puerto);
    if (socket_modulo == -1) {
        log_error(logger, "No se pudo establecer conexion con %s (%s:%s)", nombre_modulo, ip, puerto);
        return -1;
    }

    // stream_send_empty no devuelve nada: si el socket ya estaba roto, se va a notar en el recv siguiente
    stream_send_empty(socket_modulo, HANDSHAKE_planificador);

    int resultado = stream_recv_header(socket_modulo);
    if (resultado == -1) {
        log_error(logger, "Se perdio la conexion con %s durante el handshake", nombre_modulo);
        liberar_conexion(socket_modulo);
        return -1;
    }
    stream_recv_empty(socket_modulo);

    if (resultado != HANDSHAKE_ok) {
        log_error(logger, "Handshake rechazado por %s", nombre_modulo);
        liberar_conexion(socket_modulo);
        return -1;
    }

    log_info(logger, "## Conectado a %s exitosamente", nombre_modulo);
    return socket_modulo;
}


int conectar_a_placa(t_config_planificador* config, t_log* logger){
    return conectar_a_modulo(config->ip_placa, config->puerto_placa, "Placa", logger);
}

int conectar_a_storage(t_config_planificador* config, t_log* logger){
    return conectar_a_modulo(config->ip_storage, config->puerto_storage, "Storage", logger);
}

void placa_crear_job(uint32_t jid, char* path){
    t_buffer* buffer = buffer_create();
    buffer_pack(buffer, &jid, sizeof(uint32_t));
    buffer_pack_string(buffer, path);

    pthread_mutex_lock(&mutex_placa);

    stream_send(socket_placa, OP_CREAR_JOB, buffer);
    int respuesta = stream_recv_header(socket_placa);
    stream_recv_empty(socket_placa);
    pthread_mutex_unlock(&mutex_placa);
    
    buffer_destroy(buffer);

    if(respuesta != OP_PLACA_OK){
        log_error(logger, "## (%u) La Placa no pudo crear el Job", jid);
    }
}

void placa_finalizar_job(uint32_t jid){
    t_buffer* buffer = buffer_create();
    buffer_pack(buffer, &jid, sizeof(uint32_t));

    pthread_mutex_lock(&mutex_placa);
    stream_send(socket_placa, OP_FINALIZAR_JOB, buffer);
    int respuesta = stream_recv_header(socket_placa);
    if(respuesta != -1) stream_recv_empty(socket_placa);
    pthread_mutex_unlock(&mutex_placa);

    buffer_destroy(buffer);
    if(respuesta != OP_PLACA_OK)
        log_error(logger, "## (%u) La Placa no pudo finalizar el Job", jid);
}


// Manda un pedido a la Placa y espera la respuesta. Devuelve el opcode de la respuesta (-1 si se corto).
// 'respuesta' debe venir creado por quien llama; si la Placa manda datos, quedan ahi.
static int pedir_a_placa(t_op_code op, t_buffer* pedido, t_buffer* respuesta) {
    pthread_mutex_lock(&mutex_placa);
    stream_send(socket_placa, op, pedido);
    int op_respuesta = stream_recv_header(socket_placa);
    if (op_respuesta != -1) stream_recv_buffer(socket_placa, respuesta);
    pthread_mutex_unlock(&mutex_placa);
    return op_respuesta;
}

// true si la Placa reservo el espacio; la direccion logica queda en *dir_logica
bool placa_alloc(uint32_t jid, uint32_t tamanio, uint32_t* dir_logica) {
    t_buffer* pedido = buffer_create();
    buffer_pack(pedido, &jid, sizeof(uint32_t));
    buffer_pack(pedido, &tamanio, sizeof(uint32_t));
    t_buffer* respuesta = buffer_create();

    int op = pedir_a_placa(OP_PLACA_ALLOC, pedido, respuesta);

    bool ok = (op == OP_PLACA_OK);
    if (ok) buffer_unpack(respuesta, dir_logica, sizeof(uint32_t));
    buffer_destroy(pedido);
    buffer_destroy(respuesta);
    return ok;
}

bool placa_free(uint32_t jid, uint32_t dir_logica) {
    t_buffer* pedido = buffer_create();
    buffer_pack(pedido, &jid, sizeof(uint32_t));
    buffer_pack(pedido, &dir_logica, sizeof(uint32_t));
    t_buffer* respuesta = buffer_create();

    int op = pedir_a_placa(OP_PLACA_FREE, pedido, respuesta);

    buffer_destroy(pedido);
    buffer_destroy(respuesta);
    return op == OP_PLACA_OK;
}

// Pide a la Placa que cargue una pagina en memoria. Bloquea hasta que termine (hay retardo de Offload).
bool placa_cargar_pagina(uint32_t jid, uint32_t nro_pagina) {
    t_buffer* pedido = buffer_create();
    buffer_pack(pedido, &jid, sizeof(uint32_t));
    buffer_pack(pedido, &nro_pagina, sizeof(uint32_t));
    t_buffer* respuesta = buffer_create();

    int op = pedir_a_placa(OP_CARGAR_PAGINA, pedido, respuesta);

    buffer_destroy(pedido);
    buffer_destroy(respuesta);
    return op == OP_PLACA_OK;
}

bool placa_escribir_memoria(uint32_t jid, uint32_t dir_fisica, void* datos, uint32_t tamanio) {
    t_buffer* pedido = buffer_create();
    buffer_pack(pedido, &jid, sizeof(uint32_t));
    buffer_pack(pedido, &dir_fisica, sizeof(uint32_t));
    buffer_pack(pedido, &tamanio, sizeof(uint32_t));
    buffer_pack(pedido, datos, tamanio);
    t_buffer* respuesta = buffer_create();

    int op = pedir_a_placa(OP_ESCRIBIR_MEMORIA, pedido, respuesta);

    buffer_destroy(pedido);
    buffer_destroy(respuesta);
    return op == OP_PLACA_OK;
}

void placa_deslockear_paginas(uint32_t jid) {
    t_buffer* pedido = buffer_create();
    buffer_pack(pedido, &jid, sizeof(uint32_t));
    t_buffer* respuesta = buffer_create();

    int op = pedir_a_placa(OP_DESLOCKEAR_PAGINAS, pedido, respuesta);
    if (op != OP_PLACA_OK)
        log_error(logger, "## (%u) La Placa no pudo deslockear las paginas", jid);
    else
        log_info(logger, "## (%u) - Deslockeo de páginas", jid);

    buffer_destroy(pedido);
    buffer_destroy(respuesta);
}

// Devuelve un bloque con 'tamanio' bytes (hay que hacer free) o NULL si fallo
void* placa_leer_memoria(uint32_t jid, uint32_t dir_fisica, uint32_t tamanio) {
    t_buffer* pedido = buffer_create();
    buffer_pack(pedido, &jid, sizeof(uint32_t));
    buffer_pack(pedido, &dir_fisica, sizeof(uint32_t));
    buffer_pack(pedido, &tamanio, sizeof(uint32_t));
    t_buffer* respuesta = buffer_create();

    int op = pedir_a_placa(OP_LEER_MEMORIA, pedido, respuesta);

    void* datos = NULL;
    if (op == OP_RESPUESTA_MEMORIA) {
        datos = malloc(tamanio);
        buffer_unpack(respuesta, datos, tamanio);
    }
    buffer_destroy(pedido);
    buffer_destroy(respuesta);
    return datos;
}



// ---------------------------------------------------------------------------
//  Storage: Checkpoints
// ---------------------------------------------------------------------------

// Manda un pedido al Storage y espera la respuesta (una sola conversacion a la vez sobre el socket).
// Devuelve el opcode de la respuesta (-1 si se corto). Lo que mande el Storage queda en 'respuesta'.
static int pedir_a_storage(t_op_code op, t_buffer* pedido, t_buffer* respuesta) {
    pthread_mutex_lock(&mutex_storage);
    stream_send(socket_storage, op, pedido);
    int op_respuesta = stream_recv_header(socket_storage);
    if (op_respuesta != -1) stream_recv_buffer(socket_storage, respuesta);
    pthread_mutex_unlock(&mutex_storage);
    return op_respuesta;
}

bool storage_guardar(const char* nombre, const void* datos, uint32_t tamanio) {
    t_buffer* pedido = buffer_create();
    t_buffer* respuesta = buffer_create();
    buffer_pack_string(pedido, (char*) nombre);
    buffer_pack(pedido, &tamanio, sizeof(uint32_t));
    if (tamanio > 0) buffer_pack(pedido, (void*) datos, tamanio);

    int op = pedir_a_storage(OP_GUARDAR_CHECKPOINT, pedido, respuesta);
    buffer_destroy(pedido);
    buffer_destroy(respuesta);
    return op == OP_STORAGE_OK;
}

bool storage_cargar(const char* nombre, void** datos, uint32_t* tamanio) {
    t_buffer* pedido = buffer_create();
    t_buffer* respuesta = buffer_create();
    buffer_pack_string(pedido, (char*) nombre);

    int op = pedir_a_storage(OP_CARGAR_CHECKPOINT, pedido, respuesta);
    buffer_destroy(pedido);

    bool ok = false;
    if (op == OP_STORAGE_OK && respuesta->size >= sizeof(uint32_t)) {
        buffer_unpack(respuesta, tamanio, sizeof(uint32_t));
        if (respuesta->size >= *tamanio) {
            *datos = malloc(*tamanio > 0 ? *tamanio : 1);
            if (*tamanio > 0) buffer_unpack(respuesta, *datos, *tamanio);   // con 0 bytes, buffer_unpack corta el programa
            ok = true;
        }
    }
    buffer_destroy(respuesta);
    return ok;
}

bool storage_eliminar(const char* nombre) {
    t_buffer* pedido = buffer_create();
    t_buffer* respuesta = buffer_create();
    buffer_pack_string(pedido, (char*) nombre);

    int op = pedir_a_storage(OP_ELIMINAR_CHECKPOINT, pedido, respuesta);
    buffer_destroy(pedido);
    buffer_destroy(respuesta);
    return op == OP_STORAGE_OK;
}