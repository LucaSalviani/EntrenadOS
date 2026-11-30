#include "core_config.h"



void inicializar_config_core(void *module_config, t_config *config)
{
    t_config_core *core_config = (t_config_core *)module_config;

    core_config->log_level            = strdup(config_get_string_value(config, "LOG_LEVEL"));
    core_config->ip_planificador      = strdup(config_get_string_value(config, "IP_PLANIFICADOR"));
    core_config->puerto_planificador  = strdup(config_get_string_value(config, "PUERTO_PLANIFICADOR"));
    core_config->ip_placa             = strdup(config_get_string_value(config, "IP_PLACA"));
    core_config->puerto_placa         = strdup(config_get_string_value(config, "PUERTO_PLACA"));
    core_config->tam_pagina = 0;   // no es del config: la Placa lo informa en el handshake
}

void destruir_config_core(t_config_core *config)
{
    if (config == NULL) return;

    // Liberamos unicamente los campos que reservaron memoria con strdup
    free(config->log_level);
    free(config->ip_planificador);
    free(config->puerto_planificador);
    free(config->ip_placa);
    free(config->puerto_placa);
}