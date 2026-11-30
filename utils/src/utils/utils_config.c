#include "utils_config.h"

void config_init(void *module_config, char *path, t_log *logger,
                 void (*config_initializer)(void *module_config, t_config *config))
{
    // Creo el t_config temporal a partir del archivo
    t_config *config = config_create(path);
    if (config == NULL) {
        log_error(logger, "No se encontro el archivo de configuracion: \"%s\"", path);
        exit(EXIT_FAILURE);
    }

    // Llamo al inicializador especifico del modulo para cargar los campos
    config_initializer(module_config, config);
    log_info(logger, "Configuracion cargada desde \"%s\"", path);

    // Destruyo el t_config temporal, ya no lo necesito
    config_destroy(config);
}