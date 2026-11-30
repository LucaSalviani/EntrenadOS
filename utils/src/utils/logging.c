#include "logging.h"

t_log *create_logger(char *path, char *nombre, bool consola, t_log_level nivel)
{
    t_log *logger = log_create(path, nombre, consola, nivel);
    if (logger == NULL) {
        fprintf(stderr, "[logging] No se pudo crear el logger. Path \"%s\" no encontrado.\n", path);
        exit(EXIT_FAILURE);
    }
    return logger;
}