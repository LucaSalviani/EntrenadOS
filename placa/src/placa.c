#include "./include/gestor.h"

t_log* logger;
t_config_placa placa_config;

int main(int argc, char* argv[]) {

    //Chequeo que se haya pasado el archivo de config como argumento
    if (argc != 2) {
        fprintf(stderr, "Uso: %s <path_config>\n", argv[0]);
        return EXIT_FAILURE;
    }

    // Creo el logger con nivel INFO
    logger = create_logger("placa.log","PLACA", true, LOG_LEVEL_INFO);

    //Cargo la config
    
    config_init(&placa_config, argv[1], logger, inicializar_config_placa);

    // Recreo el logger con el nivel correcto del config
    log_destroy(logger);
    logger = create_logger("placa.log", "PLACA", true, log_level_from_string(placa_config.log_level));

    //inicializar estructuras de memoria y offload
    memoria_init();
    reemplazo_init();
    offload_init(); 
    jobs_init();

    //Hilo para la consola interactiva por stdin
    pthread_t hilo_consola_placa;
    pthread_create(&hilo_consola_placa, NULL, consola_placa, NULL);
    pthread_detach(hilo_consola_placa);

    //Levantar servidores / conexiones
    iniciar_servidor_placa(&placa_config, logger);

    // Al terminar el programa o recibir una señal de apagado:
    destruir_config_placa(&placa_config);
    log_destroy(logger);
    return 0;
}