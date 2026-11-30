#include "./include/gestor.h"

FILE* archivo_offload;
t_bitarray* slots_ocupados; //bitmap de slots ocupados
void* buffer_bitmap; //espacio para el bitmap
uint32_t cant_slots;
pthread_mutex_t mutex_offload;

void offload_init() {
    // "w+b": lo crea (o lo vacía si existía) y permite leer y escribir.
    // No hace falta que sobreviva entre ejecuciones: los Jobs no sobreviven a la Placa.
    archivo_offload = fopen(placa_config.path_offload, "w+b");
    if (archivo_offload == NULL) {
        log_error(logger, "No se pudo crear el Offload en %s", placa_config.path_offload);
        exit(EXIT_FAILURE);
    }
    ftruncate(fileno(archivo_offload), placa_config.tam_offload);   // TAM_OFFLOAD bytes en cero

    cant_slots = placa_config.tam_offload / placa_config.tam_pagina;

    // Bitmap de bloques libres en Offload
    size_t bytes_bitmap = (cant_slots + 7) / 8;   // 1 bit por slot, redondeado hacia arriba
    buffer_bitmap = calloc(1, bytes_bitmap);      // todos en 0 = todos libres
    slots_ocupados = bitarray_create_with_mode(buffer_bitmap, bytes_bitmap, LSB_FIRST);

    pthread_mutex_init(&mutex_offload, NULL);

    log_debug(logger, "Inicializado Offload: %u bytes en %u slots", placa_config.tam_offload, cant_slots);
}

bool hay_espacio_en_offload(uint32_t cant_paginas) {
    pthread_mutex_lock(&mutex_offload);
    uint32_t libres = 0;
    for (uint32_t i = 0; i < cant_slots; i++) {
        if (!bitarray_test_bit(slots_ocupados, i)) {
            libres++;
            if (libres >= cant_paginas) {
                pthread_mutex_unlock(&mutex_offload);
                return true;
            }
        }
    }
    pthread_mutex_unlock(&mutex_offload);
    log_warning(logger, "No hay espacio suficiente en Offload: %u páginas libres, se necesitan %u", libres, cant_paginas);
    return false;
}

int reservar_slot_offload() {
    pthread_mutex_lock(&mutex_offload);
    for (uint32_t i = 0; i < cant_slots; i++) {
        // Si el bit es 0, está libre
        if (!bitarray_test_bit(slots_ocupados, i)) {
            bitarray_set_bit(slots_ocupados, i); // Lo marcamos como ocupado (1) & reserva UN SOLO SLOT
            pthread_mutex_unlock(&mutex_offload);
            return (int) i;
        }
    }
    pthread_mutex_unlock(&mutex_offload);
    return -1; // No había ninguno libre
}

// offload.c — la inversa de reservar_slot_offload
void liberar_slot_offload(uint32_t slot) {
    pthread_mutex_lock(&mutex_offload);
    bitarray_clean_bit(slots_ocupados, slot);
    pthread_mutex_unlock(&mutex_offload);
}

void offload_leer_pagina(uint32_t slot, void* destino) {
    pthread_mutex_lock(&mutex_offload);                        // "único hilo": de a una operación
    usleep(placa_config.retardo_offload * 1000);
    fseek(archivo_offload, slot * placa_config.tam_pagina, SEEK_SET); 
    fread(destino, placa_config.tam_pagina, 1, archivo_offload);
    pthread_mutex_unlock(&mutex_offload);
}

void offload_escribir_pagina(uint32_t slot, void* origen) {
    pthread_mutex_lock(&mutex_offload);
    usleep(placa_config.retardo_offload * 1000);
    fseek(archivo_offload, slot * placa_config.tam_pagina, SEEK_SET);
    fwrite(origen, placa_config.tam_pagina, 1, archivo_offload);
    fflush(archivo_offload);   // que llegue al archivo y no quede en el buffer de stdio
    pthread_mutex_unlock(&mutex_offload);
}

// Funciones para la consola 
uint32_t offload_cant_slots_ocupados(void) {
    return cant_slots;
}

uint32_t offload_cant_slots_totales(void) {
    pthread_mutex_lock(&mutex_offload);
    uint32_t ocupados = 0;
    for (int i = 0; i < cant_slots; i++) {
        if(bitarray_test_bit(slots_ocupados, i)) {
            ocupados++;
        }
    }
    pthread_mutex_unlock(&mutex_offload);
    return ocupados;
}