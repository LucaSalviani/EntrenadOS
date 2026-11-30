#ifndef COMUNICACIONES_H_
#define COMUNICACIONES_H_

// Servidor de Cores
void iniciar_servidor_planificador(t_config_planificador* config, t_log* logger);
void* atender_cliente_planificador(void* void_args);

// Clientes (Placa y Storage)
int conectar_a_modulo(char* ip, char* puerto, char* nombre_modulo, t_log* logger);
int conectar_a_placa(t_config_planificador* config, t_log* logger);
int conectar_a_storage(t_config_planificador* config, t_log* logger);

// Placa
void placa_crear_job(uint32_t jid, char* path);
void placa_finalizar_job(uint32_t jid);
bool placa_alloc(uint32_t jid, uint32_t tamanio, uint32_t* dir_logica);
bool placa_free(uint32_t jid, uint32_t dir_logica);
bool placa_cargar_pagina(uint32_t jid, uint32_t nro_pagina);
bool placa_escribir_memoria(uint32_t jid, uint32_t dir_fisica, void* datos, uint32_t tamanio);
void placa_deslockear_paginas(uint32_t jid);
void* placa_leer_memoria(uint32_t jid, uint32_t dir_fisica, uint32_t tamanio);

// Storage (Checkpoints). Devuelven false si el Storage respondio error o se corto la conexion.
bool storage_guardar(const char* nombre, const void* datos, uint32_t tamanio);
bool storage_cargar(const char* nombre, void** datos, uint32_t* tamanio);   // *datos: hacer free
bool storage_eliminar(const char* nombre);

#endif // COMUNICACIONES_H_