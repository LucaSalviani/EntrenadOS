#ifndef PLACA_CONEXIONES_H_
#define PLACA_CONEXIONES_H_

typedef struct {
    int socket_cliente;
    t_log *logger;
} t_args_cliente;

/**
 * @brief Inicia el servidor multihilo de Placa en el puerto configurado.
 * Acepta conexiones entrantes de Planificador y Core, lanzando un hilo por cada cliente.
 */
void iniciar_servidor_placa(t_config_placa *config, t_log *logger);
void* atender_cliente_placa (void *void_args);
void atender_planificador(int socket_cliente, t_log* logger);
void atender_core(int socket_cliente, t_log* logger);

void aplicar_retardo_memoria();

//funciones auxiliares para atender planificador
void atender_crear_job(int socket, t_buffer* buffer);
void atender_finalizar_job(int socket, t_buffer* buffer);
void atender_cargar_pagina(int socket, t_buffer* buffer);

//funciones auxiliares para atender core
void atender_fetch(int socket, t_buffer* buffer);
void atender_alloc(int socket, t_buffer* buffer);
void atender_free(int socket, t_buffer* buffer);
void atender_obtener_marco(int socket, t_buffer* buffer);

//funciones auxiliares para atender planificador y core
void atender_deslockear_pags(int socket, t_buffer* buffer);
void atender_leer_memoria(int socket, t_buffer* buffer);
void atender_escribir_memoria(int socket, t_buffer* buffer);

#endif // PLACA_CONEXIONES_H_
