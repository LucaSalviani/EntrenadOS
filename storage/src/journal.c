#include "include/gestor.h"

FILE* archivo_journal = NULL;
uint32_t proximo_id_asiento = 1;
pthread_mutex_t mutex_journal = PTHREAD_MUTEX_INITIALIZER;

// -- RECUPERACION JOURNAL --
// Convierte una cadena hexadecimal de texto (ej: "A1B2C3") a bytes en memoria
void hex_a_bytes(const char* hex_str, void* dest, size_t cant_bytes) {
    uint8_t* bytes = (uint8_t*) dest;
    for (size_t i = 0; i < cant_bytes; i++) {
        char par[3] = { hex_str[2 * i], hex_str[2 * i + 1], '\0' };
        bytes[i] = (uint8_t) strtol(par, NULL, 16);
    }
}

t_asiento_recovery* asiento_recovery_create(uint32_t id) {
    t_asiento_recovery* asiento = malloc(sizeof(t_asiento_recovery));
    asiento->id = id;
    asiento->commited = false;
    asiento->applied = false;
    asiento->operaciones = list_create();
    return asiento; 
}

void asiento_recovery_destroy(t_asiento_recovery* asiento) {
    list_destroy_and_destroy_elements(asiento->operaciones, free);
    free(asiento);
}

// Al detectar que un asiento no quedó applied, leemos sus líneas y las ejecutamos directamente sobre el volumen.
void rehacer_operacion(const char* linea) {
    if (strncmp(linea, "OP_DIR_LIBRE:", 13) == 0) {
        int indice;
        if (sscanf(linea, "OP_DIR_LIBRE: Directorio %d", &indice) == 1) {
            directorio_liberar(indice);
        }
    }
    else if (strncmp(linea, "OP_DIR:", 7) == 0) {
        int indice;
        char nombre[24] = {0};
        uint32_t tamanio;
        uint32_t primer_bloque;
        if (sscanf(linea, "OP_DIR: Directorio %d - Checkpoint \"%23[^\"]\" - Tamaño %u - Bloque Inicial 0x%X",
                   &indice, nombre, &tamanio, &primer_bloque) == 4) {
            directorio_escribir(indice, nombre, tamanio, primer_bloque);
        }
    }
    else if (strncmp(linea, "OP_FAT:", 7) == 0) {
        uint32_t entrada;
        uint32_t valor;
        if (sscanf(linea, "OP_FAT: Entrada 0x%X -> Valor 0x%X", &entrada, &valor) == 2) {
            fat_escribir(entrada, valor);
        }
    } 
    else if (strncmp(linea, "OP_WRITE:", 9) == 0) {
        uint32_t bloque;
        char* hex_contenido = malloc(storage_config.tam_bloque * 2 + 1);
        if (sscanf(linea, "OP_WRITE: Bloque 0x%X - Contenido: %s", &bloque, hex_contenido) == 2) {
            void* buffer_datos = malloc(storage_config.tam_bloque);
            hex_a_bytes(hex_contenido, buffer_datos, storage_config.tam_bloque);
            
            // Escribimos directamente en el bloque del volumen mapeado
            char* destino = (char*) volumen + (size_t) bloque * storage_config.tam_bloque;
            memcpy(destino, buffer_datos, storage_config.tam_bloque);
            retardo_bloque();

            free(buffer_datos);
        }
        free(hex_contenido);
    }
}

// Conecto todo en esta función para llamarla en journal_init()
void journal_recuperar(const char* path) {
    // Abro archivo para la lectura, leo todas las lineas y armo los asientos para el recovery
    FILE* f = fopen(path, "r");
    if (f == NULL) return; // Si no existe, nada que recuperar

    t_list* asientos = list_create();
    t_asiento_recovery* actual = NULL;
    uint32_t max_id = 0;

    char* linea = NULL;
    size_t len = 0;
    ssize_t leidos;

    while((leidos = getline(&linea, &len, f)) != -1) {
        if (linea[leidos - 1] != '\n') continue;   // ultima linea cortada por la caida: se ignora
        linea[leidos - 1] = '\0';   // saco el salto de linea (a mano: string_trim_right hace realloc y rompe el buffer de getline)
        if (strlen(linea) == 0) continue;

        uint32_t id;
        if (sscanf(linea, "RECORD_STARTED: %u", &id) == 1) {
            if (id > max_id) max_id = id;
            actual = asiento_recovery_create(id);
            list_add(asientos, actual);
        }
        else if (sscanf(linea, "RECORD_COMMITED %u", &id) == 1) {
            // Buscamos el asiento correspondiente
            for (int i = 0; i < list_size(asientos); i++) {
                t_asiento_recovery* a = list_get(asientos, i);
                if (a->id == id) { a->commited = true; break; }
            }
        } 
        else if (sscanf(linea, "RECORD_APPLIED %u", &id) == 1) {
            // Buscamos el asiento correspondiente
            for (int i = 0; i < list_size(asientos); i++) {
                t_asiento_recovery* a = list_get(asientos, i);
                if (a->id == id) { a->applied = true; break; }
            }
        }
        else if (actual != NULL) {
            // Es una línea OP_* del asiento en curso
            list_add(actual->operaciones, strdup(linea));
        }
    }
    free(linea);
    fclose(f);

    // Seteo el próximo asiento
    proximo_id_asiento = max_id + 1;

    // Revisamos los asientos
    pthread_mutex_lock(&mutex_volumen);

    for (int i = 0; i < list_size(asientos); i++) {
        t_asiento_recovery* a = list_get(asientos, i);
        
        // Caso 1: Asiento commiteado pero nunca aplicado -> REDO y log aplicado
        if (a->commited && !a->applied) {
            for (int j = 0; j < list_size(a->operaciones); j++) {
                char* op = list_get(a->operaciones, j);
                rehacer_operacion(op);
            }
            // Asentamos que ahora sí fue aplicado
            journal_applied_asiento(a->id);
            log_info(logger, "## Recuperación - Asiento: %u - APLICADO", a->id);
        }
        // Caso 2: Asiento iniciado que NUNCA llegó a commitearse -> log descartado
        else if (!a->commited) {
            log_info(logger, "## Recuperación - Asiento: %u - DESCARTADO", a->id); // <--- ACÁ
        }
    }

    pthread_mutex_unlock(&mutex_volumen);

    // Limpiamos las estructuras temporales de recuperación
    list_destroy_and_destroy_elements(asientos, (void*) asiento_recovery_destroy);
}


// Escribe un string en el journal y garantiza que impacte en el disco físico como debe 
void journal_persistir_linea(const char* linea) {
    if (archivo_journal == NULL) return;

    size_t length = strlen(linea);
    fwrite(linea, sizeof(char), length, archivo_journal);
    fflush(archivo_journal);
    fsync(fileno(archivo_journal));
    // Esta secuencia garantiza que cada línea que se escriba quede forzada en disco físico de inmediato.
}

void journal_init(void) {
    char* path = string_from_format("%s/journal.txt", storage_config.path_storage);

    // 1. Abrimos el journal en modo append (se crea si no existe). Tiene que estar abierto ANTES de
    //    recuperar, porque la recuperacion agrega la marca APPLIED a los asientos que re-aplica.
    archivo_journal = fopen(path, "a+");
    if (archivo_journal == NULL) {
        log_error(logger,"No se pudo abrir o crear el archivo de Journal en: %s", path);
        free(path);
        exit (EXIT_FAILURE);
    }

    // 2. Si la caida dejo una ultima linea a medio escribir (sin salto de linea), se descarta: asi
    //    lo que se agregue despues no queda pegado a esa linea cortada
    int fd = fileno(archivo_journal);
    off_t fin = lseek(fd, 0, SEEK_END);
    off_t fin_valido = fin;
    char c;
    while (fin_valido > 0 && pread(fd, &c, 1, fin_valido - 1) == 1 && c != '\n') fin_valido--;
    if (fin_valido != fin && ftruncate(fd, fin_valido) == 0)
        log_warning(logger, "Journal: se descarto una ultima linea incompleta (%ld bytes)", (long)(fin - fin_valido));

    // 3. Si ya habia asientos, se recorre el journal y se recupera lo que quedo inconcluso
    journal_recuperar(path);
    free(path);
}

void journal_destroy(void) {
    if (archivo_journal != NULL) {
        fclose(archivo_journal);
        archivo_journal = NULL;
    }
}

uint32_t journal_iniciar_asiento(void) {
    pthread_mutex_lock(&mutex_journal);   

    uint32_t id = proximo_id_asiento++;
    char* linea = string_from_format("RECORD_STARTED: %u\n", id);
    journal_persistir_linea(linea);
    free(linea);

    log_info(logger, "## Asiento iniciado: %u", id);

    pthread_mutex_unlock(&mutex_journal);
    return id;
}

void journal_registrar_dir(uint32_t id, int indice, const char* nombre, uint32_t tamanio, uint32_t primer_bloque) {
    pthread_mutex_lock(&mutex_journal);

    char* linea = string_from_format("OP_DIR: Directorio %d - Checkpoint \"%s\" - Tamaño %u - Bloque Inicial 0x%08X\n",
                                     indice, nombre, tamanio, primer_bloque);
    journal_persistir_linea(linea);
    free(linea);

    log_info(logger, "## Asiento: %u - Modificacion: Directorio %d - Checkpoint \"%s\" - Tamaño %u - Bloque Inicial 0x%08X",
             id, indice, nombre, tamanio, primer_bloque);
    
    pthread_mutex_unlock(&mutex_journal);
}

void journal_registrar_dir_libre(uint32_t id, int indice) {
    pthread_mutex_lock(&mutex_journal);

    char* linea = string_from_format("OP_DIR_LIBRE: Directorio %d\n", indice);
    journal_persistir_linea(linea);
    free(linea);

    log_info(logger, "## Asiento: %u - Modificacion: Directorio %d (Libre)", id, indice);

    pthread_mutex_unlock(&mutex_journal);
}

void journal_registrar_fat(uint32_t id, uint32_t entrada, uint32_t valor) {
    pthread_mutex_lock(&mutex_journal);

    char* linea = string_from_format("OP_FAT: Entrada 0x%08X -> Valor 0x%08X\n", entrada, valor);
    journal_persistir_linea(linea);
    free(linea);

    log_info(logger, "## Asiento: %u - Modificacion: Entrada 0x%08X -> Valor 0x%08X", id, entrada, valor);

    pthread_mutex_unlock(&mutex_journal);
}

void journal_registrar_write(uint32_t id, uint32_t bloque, const void* datos, uint32_t tamanio) {
    pthread_mutex_lock(&mutex_journal);

    // Convertimos los bytes del bloque a una representación hexadecimal (como sugiere el enunciado)
    // Cada byte son 2 caracteres hexa (256) + 1 para el '\0'
    char* hex_str = malloc(tamanio * 2 + 1);
    const uint8_t* bytes = (const uint8_t*) datos;
    for(int i = 0; i < tamanio; i++) {
        sprintf(hex_str + (i * 2), "%02X", bytes[i]);
    }
    hex_str[tamanio * 2] = '\0';

    char* linea = string_from_format("OP_WRITE: Bloque 0x%08X - Contenido: %s\n", bloque, hex_str);
    journal_persistir_linea(linea);
    
    log_info(logger, "## Asiento: %u - Modificacion: Bloque 0x%08X", id, bloque);
    
    free(hex_str);
    free(linea);
    pthread_mutex_unlock(&mutex_journal);
}

void journal_commit_asiento(uint32_t id) {
    pthread_mutex_lock(&mutex_journal);

    // Espera del retardo_commit ANTES de asentar COMMITED
    if (storage_config.retardo_commit > 0) {
        usleep(storage_config.retardo_commit * 1000);
    }
    char* linea = string_from_format("RECORD_COMMITED %u\n", id);
    journal_persistir_linea(linea);
    free(linea);

    log_info(logger, "## Nueva marca en asiento: %u: - COMMIT", id);

    pthread_mutex_unlock(&mutex_journal);    
} 

void journal_applied_asiento(uint32_t id) {
    pthread_mutex_lock(&mutex_journal);

    char* linea = string_from_format("RECORD_APPLIED %u\n", id);
    journal_persistir_linea(linea);
    free(linea);

    log_info(logger, "## Nueva marca en asiento: %u: - APPLIED", id);

    pthread_mutex_unlock(&mutex_journal);
}