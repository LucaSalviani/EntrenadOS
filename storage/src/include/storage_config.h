#ifndef STORAGE_CONFIG_H_
#define STORAGE_CONFIG_H_

typedef struct {
    char*    puerto_escucha;
    char*    log_level;
    char*    path_storage;
    uint32_t cant_bloques;
    uint32_t tam_bloque;
    uint32_t bloques_directorio;
    uint32_t retardo_acceso_bloque;
    uint32_t retardo_commit;
} t_config_storage;

void inicializar_config_storage(void* module_config, t_config* config);
void destruir_config_storage(t_config_storage* config);

#endif // STORAGE_CONFIG_H_