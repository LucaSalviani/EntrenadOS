#ifndef CORE_CONFIG_H_
#define CORE_CONFIG_H_

#include <utils/utils.h>

typedef struct {
    char *log_level;
    char *ip_planificador;
    char *puerto_planificador;
    char *ip_placa;
    char *puerto_placa;
        uint32_t tam_pagina;   // provisorio: deberia venir de la Placa en el handshake
} t_config_core;

// Carga los campos del archivo .config en la struct t_config_core
void inicializar_config_core(void *module_config, t_config *config);
void destruir_config_core(t_config_core *config);

#endif // CORE_CONFIG_H_