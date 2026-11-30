#ifndef PLANIFICADOR_H_
#define PLANIFICADOR_H_

// ---------------------------------------------------------------------------
// Tipos del modulo
// ---------------------------------------------------------------------------

typedef enum {
    NEW,
    READY,
    EXEC,
    BLOCKED,
    EXIT
} t_estado_job;

// Una reserva de memoria dinamica del Job (para saber cuanto libera cada FREE)
typedef struct {
    uint32_t dir_logica;
    uint32_t tamanio;
} t_reserva;

// JCB: Job Control Block
typedef struct {
    uint32_t jid;
    char* path;
    t_estado_job estado;
    t_registros_core contexto; // ultimo contexto que devolvio el Core

    // Numero de rafaga: se incrementa cada vez que el Job entra a un Core.
    // RR lo usa para saber si una interrupcion sigue siendo valida.
    uint32_t rafaga;

    // Estadisticas del log de fin de Job
    unsigned long t_creacion;        // ms: cuando se creo el Job
    unsigned long t_entrada_estado;  // ms: cuando entro al estado actual
    unsigned long t_en_new;          // ms acumulados en NEW
    unsigned long t_en_ready;        // ms acumulados en READY
    uint32_t cant_syscalls;
    uint32_t cant_page_faults;
    uint32_t cant_ready_exec;        // transiciones READY => EXEC
    uint32_t mem_actual;             // bytes de memoria dinamica reservados ahora
    uint32_t mem_maxima;             // maximo de mem_actual
    t_list* reservas;                // t_reserva* de cada ALLOC vigente

     // HRRN: S, estimación de la próxima ráfaga (ms)
    double estimacion;  
} t_jcb;

typedef enum {
    ALG_FIFO,
    ALG_RR,
    ALG_HRRN
} t_tipo_algoritmo;

typedef struct {
    int socket;
    t_jcb* job; // NULL si el Core esta libre
} t_core;

typedef struct {
    int socket_cliente;
    t_log* logger;
} t_args_cliente;

// Un tramo de memoria fisica contigua (un rango puede cruzar varias paginas)
typedef struct {
    uint32_t dir_fisica;
    uint32_t tamanio;
} t_tramo;

// ---------------------------------------------------------------------------
// Globales (cada una se define en un solo .c)
// ---------------------------------------------------------------------------

// planificador.c
extern t_log* logger;
extern t_config_planificador planificador_config;
extern int socket_placa;
extern int socket_storage;
extern pthread_mutex_t mutex_placa;
extern pthread_mutex_t mutex_storage;

// planificacion.c
extern uint32_t proximo_jid;
extern t_list* cola_new;
extern t_list* cola_ready;
extern pthread_mutex_t mutex_cola_new;
extern pthread_mutex_t mutex_cola_ready;
extern pthread_mutex_t mutex_jid;
extern int cupos_disponibles; // se protege con mutex_cola_new

// cores.c
extern t_list* cores_libres;
extern t_list* cores_conectados;
extern pthread_mutex_t mutex_cores;

// ---------------------------------------------------------------------------
// planificador.c
// ---------------------------------------------------------------------------

void iniciar_flujo(char* path_job_inicial, t_config_planificador* config, t_log* logger);

#endif // PLANIFICADOR_H_