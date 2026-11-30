#ifndef PLACA_CONFIG_H
#define PLACA_CONFIG_H

typedef struct {
    char       *puerto_escucha;
    char       *log_level;
    uint32_t    tam_memoria;
    uint32_t    tam_pagina;
    uint32_t    retardo_memoria;
    char       *algoritmo_reemplazo;
    char       *path_instrucciones;
    char       *path_offload;
    uint32_t    tam_offload;
    uint32_t    retardo_offload;
} t_config_placa;


// Carga los campos del archivo .config en la struct t_config_pĺaca
void inicializar_config_placa(void* module_config, t_config *config);
void destruir_config_placa(t_config_placa* config);

#endif // PLACA_CONFIG_H