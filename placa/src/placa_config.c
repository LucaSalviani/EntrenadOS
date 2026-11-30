#include "./include/gestor.h"

void inicializar_config_placa(void* module_config, t_config* config) {
    
    t_config_placa* placa_config = (t_config_placa *)module_config;

    placa_config->puerto_escucha            = strdup(config_get_string_value(config, "PUERTO_ESCUCHA"));
    placa_config->log_level                 = strdup(config_get_string_value(config, "LOG_LEVEL"));
    placa_config->tam_memoria               = config_get_int_value(config, "TAM_MEMORIA");
    placa_config->tam_pagina                = config_get_int_value(config, "TAM_PAGINA");
    placa_config->retardo_memoria           = config_get_int_value(config, "RETARDO_MEMORIA");
    placa_config->algoritmo_reemplazo       = strdup(config_get_string_value(config, "ALGORITMO_REEMPLAZO"));
    placa_config->path_instrucciones        = strdup(config_get_string_value(config, "PATH_INSTRUCCIONES"));
    placa_config->path_offload              = strdup(config_get_string_value(config, "PATH_OFFLOAD"));
    placa_config->tam_offload               = config_get_int_value(config, "TAM_OFFLOAD");
    placa_config->retardo_offload           = config_get_int_value(config, "RETARDO_OFFLOAD");
}

void destruir_config_placa(t_config_placa* config) {
    if (config == NULL) return;

    // Liberamos únicamente los campos que reservaron memoria con strdup
    free(config->puerto_escucha);
    free(config->log_level);
    free(config->algoritmo_reemplazo);
    free(config->path_instrucciones);
    free(config->path_offload);
}