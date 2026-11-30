#include "./include/gestor.h"

void iniciar_servidor_placa(t_config_placa* config, t_log* logger) {
    
    //Inicio el servidor
    int socket_servidor = iniciar_servidor(NULL, config->puerto_escucha);
    if (socket_servidor == -1) {
        log_error(logger, "Fallo al iniciar el servidor en el puerto %s", config->puerto_escucha);
        return;
    }

    log_info(logger, "Servidor Placa iniciado en el puerto %s", config->puerto_escucha);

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
        int resultado = pthread_create(&hilo_cliente, NULL, atender_cliente_placa, args);
        if (resultado != 0) {
            log_error(logger, "No se pudo crear el hilo para el cliente.");
            free(args);
            liberar_conexion(socket_cliente);
            continue;
        }
        pthread_detach(hilo_cliente);
    }
}

void* atender_cliente_placa (void * void_args) {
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
        case HANDSHAKE_planificador:
            log_info(logger, "## Módulo: Planificador");
            stream_send_empty(socket_cliente, HANDSHAKE_ok);
            atender_planificador(socket_cliente, logger);
            break;

        case HANDSHAKE_core:
            log_info(logger, "## Módulo: Core");
            {   // El Core no conoce el tamaño de página: se lo informamos en la respuesta del handshake
                t_buffer* respuesta = buffer_create();
                uint32_t tam_pagina = placa_config.tam_pagina;
                buffer_pack(respuesta, &tam_pagina, sizeof(uint32_t));
                stream_send(socket_cliente, HANDSHAKE_ok, respuesta);
                buffer_destroy(respuesta);
            }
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
            case OP_CREAR_JOB:          atender_crear_job(socket_cliente, buffer);     break;
            case OP_FINALIZAR_JOB:      atender_finalizar_job(socket_cliente, buffer); break;
            case OP_DESLOCKEAR_PAGINAS: atender_deslockear_pags(socket_cliente, buffer); break;
            case OP_CARGAR_PAGINA:      atender_cargar_pagina(socket_cliente, buffer); break;
            case OP_PLACA_ALLOC:          atender_alloc(socket_cliente, buffer); break;
            case OP_PLACA_FREE:           atender_free(socket_cliente, buffer);  break;
            case OP_LEER_MEMORIA:       atender_leer_memoria(socket_cliente, buffer); break;
            case OP_ESCRIBIR_MEMORIA:   atender_escribir_memoria(socket_cliente, buffer); break;
            default: log_warning(logger, "Operacion desconocida del Planificador: %d", op);
        }
        buffer_destroy(buffer);
    }
    liberar_conexion(socket_cliente);
}

void atender_core(int socket_cliente, t_log* logger) {
    while (1) {
        int op = stream_recv_header(socket_cliente);
        if (op == -1) {
            log_info(logger, "Se desconecto un Core");
            break;
        }

        t_buffer* buffer = buffer_create();
        stream_recv_buffer(socket_cliente, buffer);

        switch (op) {
            case OP_FETCH_INSTRUCCION:  atender_fetch(socket_cliente, buffer); break;
            case OP_OBTENER_MARCO:      atender_obtener_marco(socket_cliente, buffer); break;
            case OP_DESLOCKEAR_PAGINAS: atender_deslockear_pags(socket_cliente, buffer); break;
            case OP_LEER_MEMORIA:       atender_leer_memoria(socket_cliente, buffer); break;
            case OP_ESCRIBIR_MEMORIA:   atender_escribir_memoria(socket_cliente, buffer); break;
            default: log_warning(logger, "Operacion desconocida del Core: %d", op);
        }
        buffer_destroy(buffer);
    }
    liberar_conexion(socket_cliente);
}

// RETARDO_MEMORIA: "tiempo que se deberá esperar para dar una respuesta"
void aplicar_retardo_memoria() {
    usleep(placa_config.retardo_memoria * 1000);
}

//FUNCIONES AUXILIARES ATENDER PLANIFICADOR

void atender_crear_job(int socket, t_buffer* buffer) {
    uint32_t jid;
    buffer_unpack(buffer, &jid, sizeof(uint32_t));
    char* nombre_archivo = buffer_unpack_string(buffer);

    bool ok = jobs_crear(jid, nombre_archivo);
    if (!ok) log_error(logger, "## JID: %u - No se pudo crear el Job", jid);

    free(nombre_archivo);

    stream_send_empty(socket, ok ? OP_PLACA_OK : OP_PLACA_ERROR);
}

void atender_finalizar_job(int socket, t_buffer* buffer) {
    uint32_t jid;
    buffer_unpack(buffer, &jid, sizeof(uint32_t));

    jobs_finalizar(jid);

    stream_send_empty(socket, OP_PLACA_OK);
}


void atender_alloc(int socket, t_buffer* buffer) {
    uint32_t jid;
    uint32_t tamanio;
    buffer_unpack(buffer, &jid, sizeof(uint32_t));
    buffer_unpack(buffer, &tamanio, sizeof(uint32_t));

    uint32_t dir_logica = paginacion_alloc(jid, tamanio);
    
    if (dir_logica == DIR_LOGICA_INVALIDA) {
    stream_send_empty(socket, OP_PLACA_ERROR);
    return;
    }

    t_buffer* respuesta = buffer_create();
    buffer_pack(respuesta, &dir_logica, sizeof(uint32_t));
    stream_send(socket, OP_PLACA_OK, respuesta);
    buffer_destroy(respuesta);
}

void atender_free(int socket, t_buffer* buffer) {
    uint32_t jid;
    uint32_t dir_logica;
    
    buffer_unpack(buffer, &jid, sizeof(uint32_t));
    buffer_unpack(buffer, &dir_logica, sizeof(uint32_t));

    bool ok = paginacion_free(jid, dir_logica);
    
    if(ok){
        log_info(logger, "## JID: %u - Free - Dirección Lógica: %u", jid, dir_logica);
    } else {
        log_error(logger, "## JID: %u - No se pudo liberar la dirección lógica %u", jid, dir_logica);
    }

    stream_send_empty(socket, ok ? OP_PLACA_OK : OP_PLACA_ERROR);
}


void atender_cargar_pagina(int socket, t_buffer* buffer) {
    uint32_t jid, nro_pagina;
    buffer_unpack(buffer, &jid, sizeof(uint32_t));
    buffer_unpack(buffer, &nro_pagina, sizeof(uint32_t));

    bool ok = paginacion_cargar_pagina(jid, nro_pagina);
    stream_send_empty(socket, ok ? OP_PLACA_OK : OP_PLACA_ERROR);
}

//FUNCIONES AUXILIARES ATENDER CORE

void atender_fetch(int socket, t_buffer* buffer) {
    uint32_t jid, pc;
    buffer_unpack(buffer, &jid, sizeof(uint32_t));
    buffer_unpack(buffer, &pc, sizeof(uint32_t));

    char* instruccion = jobs_obtener_instruccion(jid, pc);

    if (instruccion == NULL) {
        log_error(logger, "## JID: %u - No existe la instrucción %u", jid, pc);
        stream_send_empty(socket, OP_PLACA_ERROR);
        return;
    }

    // La línea ya trae la instrucción con sus argumentos ("SET AX 6")
    log_info(logger, "## JID: %u - Obtener instrucción: %u - Instrucción: %s", jid, pc, instruccion);

    aplicar_retardo_memoria();   // la Placa tarda RETARDO_MEMORIA en responder cada FETCH

    t_buffer* respuesta = buffer_create();
    buffer_pack_string(respuesta, instruccion);
    stream_send(socket, OP_RESPUESTA_FETCH, respuesta);
    buffer_destroy(respuesta);
    free(instruccion);
}

void atender_obtener_marco(int socket, t_buffer* buffer) {
    uint32_t jid;
    uint32_t nro_pagina;
    buffer_unpack(buffer, &jid, sizeof(uint32_t));
    buffer_unpack(buffer, &nro_pagina, sizeof(uint32_t));

    int marco = paginacion_obtener_marco(jid, nro_pagina);

    if (marco == MARCO_PAGE_FAULT) {
        stream_send_empty(socket, OP_PAGE_FAULT);   // usá el nombre que le pusieron al op code
        return;
    }
    if (marco == MARCO_INVALIDO) {
        log_error(logger, "## JID: %u - Página %u inexistente", jid, nro_pagina);
        stream_send_empty(socket, OP_PLACA_ERROR);
        return;
    }

    uint32_t marco_u = marco;
    t_buffer* respuesta = buffer_create();
    buffer_pack(respuesta, &marco_u, sizeof(uint32_t));
    stream_send(socket, OP_RESPUESTA_MARCO, respuesta);
    buffer_destroy(respuesta);
}

// FUNCIONES AUXILIARES TANTO PARA PLACA COMO PARA CORE

void atender_deslockear_pags(int socket, t_buffer* buffer) {
    uint32_t jid;
    buffer_unpack(buffer, &jid, sizeof(uint32_t));

    bool ok = paginacion_deslockear_pags(jid);

    if (ok) {
        log_info(logger, "## JID: %u - Páginas deslockeadas", jid);
        stream_send_empty(socket, OP_PLACA_OK);
    } 
    else {
        log_warning(logger, "[Deslockeo] No se pudo deslockear páginas: Job JID %u no encontrado", jid);
        stream_send_empty(socket, OP_PLACA_ERROR);
    }
}

void atender_leer_memoria(int socket, t_buffer* buffer) {
    uint32_t jid;
    uint32_t dir_fisica;
    uint32_t tamanio;
    buffer_unpack(buffer, &jid, sizeof(uint32_t));
    buffer_unpack(buffer, &dir_fisica, sizeof(uint32_t));
    buffer_unpack(buffer, &tamanio, sizeof(uint32_t));

    // El log y el retraso de memoria están dentro de la función.
    void *datos = paginacion_leer(jid, dir_fisica, tamanio);

    t_buffer *respuesta = buffer_create();
    buffer_pack(respuesta, datos, tamanio);
    stream_send(socket, OP_RESPUESTA_MEMORIA, respuesta);
    buffer_destroy(respuesta);
    free(datos);
}

void atender_escribir_memoria(int socket, t_buffer* buffer) {
    uint32_t jid;
    uint32_t dir_fisica;
    uint32_t tamanio;
    buffer_unpack(buffer, &jid, sizeof(uint32_t));
    buffer_unpack(buffer, &dir_fisica, sizeof(uint32_t));
    buffer_unpack(buffer, &tamanio, sizeof(uint32_t));

    // Desempaquetamos los bytes que se van a escribir
    void *datos = malloc(tamanio);
    buffer_unpack(buffer, datos, tamanio);

    // Ejecutamos la escritura en memoria
    paginacion_escribir(jid, dir_fisica, tamanio, datos);
    free(datos);

    // Respondemos confirmación al cliente (Core o Planificador)
    stream_send_empty(socket, OP_PLACA_OK);
}