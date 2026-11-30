#ifndef LOGGING_H_
#define LOGGING_H_

#include <stdbool.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <commons/log.h>

/**
 * @brief Crea un logger chequeando errores. Sale con EXIT_FAILURE si falla.
 *
 * @param path       Path al archivo de log (ej: "../kernel_scheduler.log")
 * @param nombre     Nombre del modulo (ej: "KERNEL_SCHEDULER")
 * @param consola    true = imprime tambien por stdout
 * @param nivel      LOG_LEVEL_TRACE/DEBUG/INFO/WARNING/ERROR
 * @return           Puntero al logger creado
 *
 * @example t_log *logger = create_logger("../ks.log", "KS", true, LOG_LEVEL_INFO);
 */
t_log *create_logger(char *path, char *nombre, bool consola, t_log_level nivel);

#endif // LOGGING_H_