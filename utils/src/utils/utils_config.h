#ifndef UTILS_CONFIG_H_
#define UTILS_CONFIG_H_

#include <stdlib.h>
#include <commons/config.h>
#include <commons/log.h>

/**
 * @brief Inicializa la estructura de configuracion de un modulo.
 *        Lee el archivo .config, llama al inicializador especifico del modulo
 *        y destruye el t_config temporal. Sale con EXIT_FAILURE si el path no existe.
 * 
 * @param module_config:      Puntero a la struct de config del modulo
 * @param path:               Path al archivo .config (ej: argv[1])
 * @param logger:             Logger del modulo
 * @param config_initializer: Puntero a funcion que carga los campos del modulo
 * 
 * @example config_init(&miConfig, argv[1], logger, inicializar_config_cpu);
 */
void config_init(void *module_config, char *path, t_log *logger,
                 void (*config_initializer)(void *module_config, t_config *config));


#endif // UTILS_CONFIG_H_