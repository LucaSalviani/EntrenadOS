#ifndef STORAGE_H_
#define STORAGE_H_

typedef struct {
    int socket_cliente;
    t_log* logger;
} t_args_cliente;

extern t_log* logger;
extern t_config_storage storage_config;

#endif // STORAGE_H_