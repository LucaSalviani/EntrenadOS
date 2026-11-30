#include "include/gestor.h"

void inicializar_config_storage(void* module_config, t_config* config) {
    t_config_storage* storage_config = (t_config_storage*) module_config;

    storage_config->puerto_escucha        = strdup(config_get_string_value(config, "PUERTO_ESCUCHA"));
    storage_config->log_level             = strdup(config_get_string_value(config, "LOG_LEVEL"));
    storage_config->path_storage          = strdup(config_get_string_value(config, "PATH_STORAGE"));
    storage_config->cant_bloques          = config_get_int_value(config, "CANT_BLOQUES");
    storage_config->tam_bloque            = config_get_int_value(config, "TAM_BLOQUE");
    storage_config->bloques_directorio    = config_get_int_value(config, "BLOQUES_DIRECTORIO");
    storage_config->retardo_acceso_bloque = config_get_int_value(config, "RETARDO_ACCESO_BLOQUE");
    storage_config->retardo_commit        = config_get_int_value(config, "RETARDO_COMMIT");
}

void destruir_config_storage(t_config_storage* config) {
    if (config == NULL) return;
    free(config->puerto_escucha);
    free(config->log_level);
    free(config->path_storage);
}