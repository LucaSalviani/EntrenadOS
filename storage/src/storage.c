#include "include/gestor.h"

t_log* logger;
t_config_storage storage_config;

// Ctrl+C / kill: el volumen esta mapeado MAP_SHARED, asi que lo escrito ya es del archivo; solo hay que salir.
static void terminar(int sig) {
    (void) sig;
    _exit(0);
}

int main(int argc, char* argv[]) {
    if (argc != 2) {
        fprintf(stderr, "Uso: %s <path_config>\n", argv[0]);
        return EXIT_FAILURE;
    }

    rl_catch_signals = 0;       // que readline no se apropie de SIGINT/SIGTERM
    signal(SIGINT, terminar);
    signal(SIGTERM, terminar);
    signal(SIGPIPE, SIG_IGN);   // responderle a un cliente caído no tiene que matar al Storage

    logger = create_logger("storage.log", "STORAGE", true, LOG_LEVEL_INFO);
    config_init(&storage_config, argv[1], logger, inicializar_config_storage);

    log_destroy(logger);
    logger = create_logger("storage.log", "STORAGE", true, log_level_from_string(storage_config.log_level));

    volumen_init();
    journal_init();
    
    pthread_t hilo_consola;
    pthread_create(&hilo_consola, NULL, consola, NULL);
    pthread_detach(hilo_consola);

    iniciar_servidor_storage(&storage_config, logger);   // bloqueante: siempre al final

    journal_destroy();
    destruir_config_storage(&storage_config);
    log_destroy(logger);
    return 0;
}