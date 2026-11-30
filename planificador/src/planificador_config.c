#include "include/gestor.h"

void inicializar_config_planificador(void* module_config, t_config* config) {
    
    t_config_planificador* planificador_config = (t_config_planificador *)module_config;

    planificador_config->puerto_escucha            = strdup(config_get_string_value(config, "PUERTO_ESCUCHA"));
    planificador_config->ip_placa                 = strdup(config_get_string_value(config, "IP_PLACA"));
    planificador_config->puerto_placa               = strdup(config_get_string_value(config, "PUERTO_PLACA"));
    planificador_config->ip_storage              = strdup(config_get_string_value(config, "IP_STORAGE"));
    planificador_config->puerto_storage           = strdup(config_get_string_value(config, "PUERTO_STORAGE"));
    planificador_config->log_level           = strdup(config_get_string_value(config, "LOG_LEVEL"));
    planificador_config->algoritmo_planificacion       = strdup(config_get_string_value(config, "ALGORITMO_PLANIFICACION"));
    planificador_config->rr_quantum        = config_get_int_value(config, "RR_QUANTUM");
    planificador_config->estimacion_inicial              = config_get_int_value(config, "ESTIMACION_INICIAL");
    planificador_config->hrrn_alfa               = config_get_double_value(config, "HRRN_ALFA");
    planificador_config->grado_multiprogramacion           = config_get_int_value(config, "GRADO_MULTIPROGRAMACION");
    planificador_config->path_datos           = strdup(config_get_string_value(config, "PATH_DATOS"));
    planificador_config->retardo_loader           = config_get_int_value(config, "RETARDO_LOADER");
    planificador_config->path_reportes           = strdup(config_get_string_value(config, "PATH_REPORTES"));
}

void destruir_config_planificador(t_config_planificador* config) {
    if (config == NULL) return;

    // Liberamos únicamente los campos que reservaron memoria con strdup
    free(config->ip_placa);
    free(config->puerto_placa);
    free(config->ip_storage);
    free(config->puerto_storage);
    free(config->puerto_escucha);
    free(config->log_level);
    free(config->algoritmo_planificacion);
    free(config->path_datos);
    free(config->path_reportes);
}