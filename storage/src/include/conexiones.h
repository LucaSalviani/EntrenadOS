#ifndef CONEXIONES_H_STORAGE
#define CONEXIONES_H_STORAGE

void iniciar_servidor_storage(t_config_storage* config, t_log* logger);
void* atender_cliente_storage(void* void_args);
void atender_planificador(int socket_cliente, t_log* logger);
void atender_guardar(int socket, t_buffer* buffer);
void atender_cargar(int socket, t_buffer* buffer);
void atender_eliminar(int socket, t_buffer* buffer);    

#endif // CONEXIONES_H_STORAGE