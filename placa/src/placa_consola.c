#include "./include/gestor.h"
#include <readline/readline.h>
#include <readline/history.h>

static void imprimir_job_tls(char* clave, void* valor) {
    t_job_placa* job = (t_job_placa*) valor;

    uint32_t pags_totales = 0;
    uint32_t pags_residentes = 0;

    for (int i = 0; i < list_size(job->tabla_paginas); i++) {
        t_entrada_pagina *pag = list_get(job->tabla_paginas, i);
        if (pag != NULL && pag->asignado) {
            pags_totales++;
            if (pag->presencia) {
                pags_residentes++;
            }
        }
    }
    printf("JID: %-5u | Páginas Conjunto Residente: %-4u | Páginas Totales: %-4u\n", job->jid, pags_residentes, pags_totales);
}

// Contador de frames lockeados. Es global del archivo porque una función
// común no puede ver las variables locales de comando_info.
static uint32_t lockeados_contados;

static void contar_lockeados(char *clave, void *valor) {
    t_job_placa *job = (t_job_placa*) valor;
    for (int i = 0; i < list_size(job->tabla_paginas); i++) {
        t_entrada_pagina *pag = list_get(job->tabla_paginas, i);
        if (pag != NULL && pag->asignado && pag->presencia && pag->lockeado) {
            lockeados_contados++;
        }
    }
}

static void comando_tls(void) {
    pthread_mutex_lock(&mutex_memoria);

    printf("\n=== TABLA DE JOBS (TLS) ===\n");
    if (dictionary_is_empty(jobs)) {
        printf("No hay Jobs registrados en el sistema.\n");
    } else {
        dictionary_iterator(jobs, imprimir_job_tls);
    }
    printf("===========================\n\n");

    pthread_mutex_unlock(&mutex_memoria);
}

static void comando_info(void) {
    pthread_mutex_lock(&mutex_memoria);

    // 1. Cant frames libres y totales, porcentaje de memoria
    uint32_t frames_libres = 0;
    for (int i = 0; i < cant_marcos; i++) {
        if (marcos[i].libre) {
            frames_libres++;
        }
    }
    uint32_t frames_ocupados = cant_marcos - frames_libres;
    double porcentaje_memoria = cant_marcos > 0 ? ((double) frames_ocupados / cant_marcos)*100.0 : 0.0;

    // 2. Cant frames lockeados (recorremos las páginas residentes de los jobs)
    lockeados_contados = 0;
    dictionary_iterator(jobs, contar_lockeados);
    uint32_t frames_lockeados = lockeados_contados;

    // 3. Cant de jobs actuales
    int cant_jobs = dictionary_size(jobs);

    pthread_mutex_unlock(&mutex_memoria);

    // 4. Slots del offload y porcentaje de offload
    uint32_t slots_totales = offload_cant_slots_totales();
    uint32_t slots_ocupados = offload_cant_slots_ocupados();
    double porcentaje_offload = slots_totales > 0 ? ((double) slots_ocupados / slots_totales) * 100.0 : 0.0;

    // 5. Ya con toda la información imprimimos en un formato human-readable
    printf("\n=== INFO ===\n");
    printf("Memoria ocupada:   %.2f%%\n", porcentaje_memoria);
    printf("Offload ocupado:   %.2f%%\n", porcentaje_offload);
    printf("Frames (L/K/T):    %u libres / %u lockeados / %u totales\n", frames_libres, frames_lockeados, cant_marcos);
    printf("Jobs actuales:     %d\n", cant_jobs);
    printf("============\n\n");
}


void *consola_placa(void* arg) {
    while (1) {
        char* linea = readline("placa> ");
        if (linea == NULL) break;   // EOF (Ctrl+D)

        string_trim(&linea);
        if (string_is_empty(linea)) {
            free(linea);
            continue;
        }
        add_history(linea);

        char** tokens = string_split(linea, " ");
        int cant = string_array_size(tokens);

        if(cant > 0) {
            if (strcasecmp(tokens[0], "INFO") == 0) {
                comando_info();
            }
            else if (strcasecmp(tokens[0], "TLS") == 0) {
                comando_tls();
            }
            else {
                printf("Comandos disponibles: INFO | TLS\n");
            }
        }

        string_array_destroy(tokens);
        free(linea);
    }
    return NULL;
}