#include "include/gestor.h"

static t_tipo_algoritmo algoritmo;

void parsear_algoritmo(char* nombre) {
    if (strcmp(nombre, "FIFO") == 0)      algoritmo = ALG_FIFO;
    else if (strcmp(nombre, "RR") == 0)   algoritmo = ALG_RR;
    else if (strcmp(nombre, "HRRN") == 0) algoritmo = ALG_HRRN;
    else {
        log_warning(logger, "Algoritmo '%s' desconocido, uso FIFO", nombre);
        algoritmo = ALG_FIFO;
    }
}

// ===========================================================================
//  FIFO: sale el que lleva mas tiempo en READY (el primero de la cola)
// ===========================================================================

static t_jcb* seleccionar_fifo(t_list* cola_ready) {
    return list_remove(cola_ready, 0);
}

// ===========================================================================
//  RR: igual que FIFO, pero ningun Job puede ejecutar mas de RR_QUANTUM ms seguidos
//
//  Como funciona:
//   1. Cuando un Job entra a un Core se pone en marcha un "cronometro" (un hilo).
//   2. El cronometro duerme RR_QUANTUM ms.
//   3. Al despertar, le pide a cores.c que le mande OP_INTERRUPCION al Job.
//   4. El Core devuelve el Job (OP_JOB_DESALOJADO) y el Job va al final de READY.
//
//  El problema: mientras el cronometro dormia, el Job pudo terminar, o ser
//  desalojado y volver a entrar, o el Core pudo desconectarse. El cronometro no
//  se entera. Para no interrumpir a quien no corresponde, cada vez que un Job
//  entra a un Core se le suma 1 a job->rafaga ("esta es la vez N que ejecuta"),
//  y el cronometro se acuerda de que numero le tocaba. Al despertar solo
//  interrumpe si ese Job sigue en un Core Y en esa misma vez. Si no, no hace nada.
//
//  Por eso el cronometro se guarda el jid y la rafaga, y NO un puntero al Job:
//  si el Job termino, el puntero apuntaria a memoria liberada.
// ===========================================================================

typedef struct {
    uint32_t jid;
    uint32_t rafaga;
} t_cronometro;

static void* hilo_cronometro(void* arg) {
    t_cronometro cronometro = *(t_cronometro*) arg;
    free(arg);

    struct timespec espera = { planificador_config.rr_quantum / 1000, (planificador_config.rr_quantum % 1000) * 1000000L };
    nanosleep(&espera, NULL);

    enviar_interrupcion(cronometro.jid, cronometro.rafaga); // cores.c decide si todavia corresponde
    return NULL;
}

void iniciar_quantum(t_jcb* job) {
    if (algoritmo != ALG_RR) return;

    t_cronometro* arg = malloc(sizeof(t_cronometro));
    arg->jid = job->jid;
    arg->rafaga = job->rafaga;

    pthread_t hilo;
    if (pthread_create(&hilo, NULL, hilo_cronometro, arg) != 0) {
        log_error(logger, "## (%u) No se pudo crear el hilo del quantum", job->jid);
        free(arg);
        return;
    }
    pthread_detach(hilo); // nadie lo espera: termina solo despues de interrumpir (o no)
}

// ===========================================================================
//  HRRN: sale el de mayor tasa de respuesta R = (W + S) / S
//   W: lo que lleva esperando en READY desde que entró
//   S: la estimación de su próxima ráfaga
//  No es desalojante: una vez en el Core, el Job ejecuta hasta que lo deja.
//  A igual R gana el que está primero en la cola (el que llegó antes).
// ===========================================================================

static t_jcb* seleccionar_hrrn(t_list* cola_ready) {
    unsigned long ahora = ahora_ms();
    int elegido = 0;
    double mejor = -1;

    for (int i = 0; i < list_size(cola_ready); i++) {
        t_jcb* job = list_get(cola_ready, i);
        double w = ahora - job->t_entrada_estado;
        double s = job->estimacion < 1 ? 1 : job->estimacion;   // evita dividir por 0
        double prioridad = (w + s) / s;

        log_info(logger, "## (%u) - Prioridad HRRN calculada: %.2f - Estimación próxima ráfaga: %.2f",
                 job->jid, prioridad, job->estimacion);

        if (prioridad > mejor) {   // estricto: a igual prioridad queda el que llegó antes
            mejor = prioridad;
            elegido = i;
        }
    }
    return list_remove(cola_ready, elegido);
}

// ===========================================================================
//  SELECCION: lo que usa el corto plazo
// ===========================================================================

t_jcb* seleccionar_siguiente_ready(t_list* cola_ready) {
    if (list_is_empty(cola_ready)) return NULL;

    switch (algoritmo) {
        case ALG_FIFO:
            return seleccionar_fifo(cola_ready);
        case ALG_RR:   // RR elige igual que FIFO; lo que cambia es el quantum
            return seleccionar_fifo(cola_ready);
        case ALG_HRRN:
            return seleccionar_hrrn(cola_ready);
    }
    return NULL;
}