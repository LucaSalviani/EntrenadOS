#include "include/gestor.h"

t_list* cola_new;
t_list* cola_ready;
t_list* cores_libres;

t_log* logger;
t_config_planificador planificador_config;
int socket_placa;
int socket_storage;
pthread_mutex_t mutex_placa;
pthread_mutex_t mutex_storage;
int cupos_disponibles;

pthread_mutex_t mutex_cola_new;
pthread_mutex_t mutex_cola_ready;
pthread_mutex_t mutex_cores;

uint32_t proximo_jid;
pthread_mutex_t mutex_jid;

char* path_job_inicial;

int main(int argc, char* argv[]) {
    
    if(argc != 3){
        printf("Uso %s: [Archivo Config] [Path Job Inicial]", argv[0]);
        return EXIT_FAILURE;
    }

    signal(SIGPIPE, SIG_IGN);
    
    // Creo el logger con nivel INFO
    logger = create_logger("planificador.log", "PLANIFICADOR", true, LOG_LEVEL_INFO);

    //Cargo la config
    config_init(&planificador_config, argv[1], logger, inicializar_config_planificador);

    //Cargo el path del job inicial
    path_job_inicial = strdup(argv[2]);

    // Recreo el logger con el nivel correcto del config
    log_destroy(logger);
    logger = create_logger("planificador.log", "PLANIFICADOR", true, log_level_from_string(planificador_config.log_level));

    iniciar_planificador();

    //levantar servidores / conexiones
    socket_placa = conectar_a_placa(&planificador_config, logger);
    socket_storage = conectar_a_storage(&planificador_config, logger);
     
    if (socket_placa == -1 || socket_storage == -1) {
            log_error(logger, "No se pudo iniciar el Planificador: conexiones fallidas.");
            if (socket_placa != -1) liberar_conexion(socket_placa);
            if (socket_storage != -1) liberar_conexion(socket_storage);
            destruir_config_planificador(&planificador_config);
            log_destroy(logger);
            return EXIT_FAILURE;
        }

    iniciar_flujo(path_job_inicial, &planificador_config, logger);

    // Al terminar el programa o recibir una señal de apagado:
    destruir_config_planificador(&planificador_config);
    log_destroy(logger);
    return 0;
}



void iniciar_flujo(char* path_job_inicial,t_config_planificador* config, t_log* logger) {
    // Job inicial (JID 0): queda en NEW y el largo plazo lo pasa a READY
    init_job(path_job_inicial);

    // Bloqueante: cada Core que se conecta dispara el corto plazo
    iniciar_servidor_planificador(config, logger);
}
