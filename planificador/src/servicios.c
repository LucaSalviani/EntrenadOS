#include "include/gestor.h"

// Un pedido a un servicio. Algunos campos solo los usa un servicio.
typedef struct {
    t_jcb* job;
    char* archivo;      // Loader
    uint32_t tamanio;
    t_list* tramos;     // lista de t_tramo*
    int operacion;      // Storage: t_operacion_checkpoint
    bool fallo;         // el servicio lo marca si no pudo completar el pedido: el Job se finaliza
} t_pedido;

typedef struct {
    char* nombre;
    t_list* cola;
    pthread_mutex_t mutex;
    sem_t pedidos;                  // cuantos pedidos hay esperando
    void (*atender)(t_pedido*);     // el trabajo propio de este servicio
} t_servicio;

static t_servicio loader;
static t_servicio labeler;
static t_servicio logger_servicio;
static t_servicio storage_servicio;

static void pedido_destroy(t_pedido* pedido) {
    free(pedido->archivo);
    if (pedido->tramos != NULL) list_destroy_and_destroy_elements(pedido->tramos, free);
    free(pedido);
}

// Hilo de un servicio: atiende de a un pedido, en orden FIFO
static void* hilo_servicio(void* arg) {
    t_servicio* servicio = arg;
    while (1) {
        sem_wait(&servicio->pedidos);

        pthread_mutex_lock(&servicio->mutex);
        t_pedido* pedido = list_remove(servicio->cola, 0);
        pthread_mutex_unlock(&servicio->mutex);

        t_jcb* job = pedido->job;
        log_info(logger, "## (%u) inicia %s", job->jid, servicio->nombre);

        servicio->atender(pedido);
        placa_deslockear_paginas(job->jid);

        bool fallo = pedido->fallo;
        pedido_destroy(pedido);

        if (fallo) {
            log_info(logger, "## (%u) finalizó %s con error", job->jid, servicio->nombre);
            finalizar_job(job, "STORAGE_ERROR");
        } else {
            log_info(logger, "## (%u) finalizó %s y pasa a READY", job->jid, servicio->nombre);
            desbloquear_job(job);
        }
    }
    return NULL;
}

static void iniciar_servicio(t_servicio* servicio, char* nombre, void (*atender)(t_pedido*)) {
    servicio->nombre = nombre;
    servicio->cola = list_create();
    servicio->atender = atender;
    pthread_mutex_init(&servicio->mutex, NULL);
    sem_init(&servicio->pedidos, 0, 0);

    pthread_t hilo;
    pthread_create(&hilo, NULL, hilo_servicio, servicio);
    pthread_detach(hilo);
}

static void encolar_pedido(t_servicio* servicio, t_pedido* pedido) {
    pthread_mutex_lock(&servicio->mutex);
    list_add(servicio->cola, pedido);
    pthread_mutex_unlock(&servicio->mutex);
    sem_post(&servicio->pedidos);
}

static t_pedido* crear_pedido(t_jcb* job, char* archivo, uint32_t tamanio, t_list* tramos) {
    t_pedido* pedido = malloc(sizeof(t_pedido));
    pedido->job = job;
    pedido->archivo = archivo;   // el pedido se hace dueño de archivo y tramos
    pedido->tamanio = tamanio;
    pedido->tramos = tramos;
    pedido->operacion = 0;
    pedido->fallo = false;
    return pedido;
}

// Reparte 'datos' en orden entre los tramos y los escribe en la Placa
static void escribir_en_tramos(uint32_t jid, char* datos, t_list* tramos) {
    uint32_t offset = 0;
    for (int i = 0; i < list_size(tramos); i++) {
        t_tramo* tramo = list_get(tramos, i);
        log_info(logger, "## (%u) - Escritura - Dirección Física: %u - Tamaño: %u",
                 jid, tramo->dir_fisica, tramo->tamanio);
        if (!placa_escribir_memoria(jid, tramo->dir_fisica, datos + offset, tramo->tamanio))
            log_error(logger, "## (%u) La Placa no pudo escribir en %u", jid, tramo->dir_fisica);
        offset += tramo->tamanio;
    }
}

// Lee de la Placa todos los tramos y los junta en un solo bloque (hay que hacer free)
static char* leer_de_tramos(uint32_t jid, uint32_t tamanio, t_list* tramos) {
    char* datos = calloc(1, tamanio + 1);
    uint32_t offset = 0;
    for (int i = 0; i < list_size(tramos); i++) {
        t_tramo* tramo = list_get(tramos, i);
        log_info(logger, "## (%u) - Lectura - Dirección Física: %u - Tamaño: %u",
                 jid, tramo->dir_fisica, tramo->tamanio);
        void* parte = placa_leer_memoria(jid, tramo->dir_fisica, tramo->tamanio);
        if (parte == NULL) {
            log_error(logger, "## (%u) La Placa no pudo leer en %u", jid, tramo->dir_fisica);
        } else {
            memcpy(datos + offset, parte, tramo->tamanio);
            free(parte);
        }
        offset += tramo->tamanio;
    }
    return datos;
}

// ===========================================================================
//  LOADER: lee un archivo y lo escribe en la memoria del Job
// ===========================================================================

static void atender_loader(t_pedido* pedido) {
    uint32_t jid = pedido->job->jid;

    char* ruta = string_from_format("%s%s", planificador_config.path_datos, pedido->archivo);
    FILE* archivo = fopen(ruta, "rb");
    if (archivo == NULL) {
        log_error(logger, "## (%u) No se pudo abrir el archivo %s", jid, ruta);
        free(ruta);
        return;
    }
    free(ruta);

    char* datos = calloc(1, pedido->tamanio);   // si el archivo es mas corto, el resto queda en 0
    fread(datos, 1, pedido->tamanio, archivo);
    fclose(archivo);

    struct timespec espera = { planificador_config.retardo_loader / 1000,
                               (planificador_config.retardo_loader % 1000) * 1000000L };
    nanosleep(&espera, NULL);

    escribir_en_tramos(jid, datos, pedido->tramos);
    free(datos);
}

void servicio_loader_encolar(t_jcb* job, char* archivo, uint32_t tamanio, t_list* tramos) {
    encolar_pedido(&loader, crear_pedido(job, archivo, tamanio, tramos));
}

// ===========================================================================
//  LABELER: pide N caracteres por teclado y los escribe en la memoria del Job
// ===========================================================================

static void atender_labeler(t_pedido* pedido) {
    uint32_t jid = pedido->job->jid;
    log_info(logger, "## (%u) - Ingrese %u caracteres:", jid, pedido->tamanio);

    char* texto = calloc(1, pedido->tamanio + 1);   // si el usuario escribe menos, el resto queda en 0
    char* linea = NULL;
    size_t capacidad = 0;
    if (getline(&linea, &capacidad, stdin) != -1) {
        linea[strcspn(linea, "\n")] = '\0';
        size_t n = strlen(linea);
        if (n > pedido->tamanio) n = pedido->tamanio;   // si escribe de mas, se descarta lo que sobra
        memcpy(texto, linea, n);
    }
    free(linea);

    escribir_en_tramos(jid, texto, pedido->tramos);
    free(texto);
}

void servicio_labeler_encolar(t_jcb* job, uint32_t tamanio, t_list* tramos) {
    encolar_pedido(&labeler, crear_pedido(job, NULL, tamanio, tramos));
}

// ===========================================================================
//  LOGGER: lee N bytes de la memoria del Job y los escribe en hexadecimal
// ===========================================================================

static void atender_logger(t_pedido* pedido) {
    uint32_t jid = pedido->job->jid;
    char* datos = leer_de_tramos(jid, pedido->tamanio, pedido->tramos);

    char* hex = malloc(pedido->tamanio * 2 + 1);
    for (uint32_t i = 0; i < pedido->tamanio; i++)
        sprintf(hex + i * 2, "%02X", (unsigned char) datos[i]);
    hex[pedido->tamanio * 2] = '\0';

    FILE* reporte = fopen(planificador_config.path_reportes, "a");
    if (reporte == NULL) {
        log_error(logger, "## (%u) No se pudo abrir el archivo de reportes", jid);
    } else {
        fprintf(reporte, "## (%u) - %s\n", jid, hex);
        fclose(reporte);
    }
    free(hex);
    free(datos);
}

void servicio_logger_encolar(t_jcb* job, uint32_t tamanio, t_list* tramos) {
    encolar_pedido(&logger_servicio, crear_pedido(job, NULL, tamanio, tramos));
}

static void atender_storage(t_pedido* pedido) {
    uint32_t jid = pedido->job->jid;

    switch (pedido->operacion) {
    case CHECKPOINT_GUARDAR: {
        char* datos = leer_de_tramos(jid, pedido->tamanio, pedido->tramos);
        if (!storage_guardar(pedido->archivo, datos, pedido->tamanio))
            pedido->fallo = true;
        free(datos);
        break;
    }
    case CHECKPOINT_CARGAR: {
        void* datos = NULL;
        uint32_t tam_checkpoint = 0;
        if (!storage_cargar(pedido->archivo, &datos, &tam_checkpoint)) {
            pedido->fallo = true;
            break;
        }
        if (tam_checkpoint != pedido->tamanio)
            log_warning(logger, "Checkpoint %s tiene %u bytes y se pidieron %u",
                        pedido->archivo, tam_checkpoint, pedido->tamanio);
        char* a_escribir = calloc(1, pedido->tamanio + 1);
        memcpy(a_escribir, datos, tam_checkpoint < pedido->tamanio ? tam_checkpoint : pedido->tamanio);
        escribir_en_tramos(jid, a_escribir, pedido->tramos);
        free(a_escribir);
        free(datos);
        break;
    }
    case CHECKPOINT_ELIMINAR:
        if (!storage_eliminar(pedido->archivo))
            log_warning(logger, "No se pudo eliminar el Checkpoint %s", pedido->archivo);
        break;
    }
}

void servicio_storage_encolar(t_jcb* job, t_operacion_checkpoint operacion, char* nombre, uint32_t tamanio, t_list* tramos) {
    t_pedido* pedido = crear_pedido(job, nombre, tamanio, tramos);
    pedido->operacion = operacion;
    encolar_pedido(&storage_servicio, pedido);
}

void iniciar_servicios(void) {
    iniciar_servicio(&loader, "Loader", atender_loader);
    iniciar_servicio(&labeler, "Labeler", atender_labeler);
    iniciar_servicio(&logger_servicio, "Logger", atender_logger);
    iniciar_servicio(&storage_servicio, "Storage", atender_storage);
}