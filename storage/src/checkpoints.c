#include "include/gestor.h"

// Requiere mutex_volumen tomado. Devuelve el contenido completo (hay que hacerle free),
// o NULL si no existe o si su cadena de la FAT esta danada. El tamanio queda en *tamanio.
void* checkpoint_leer(const char* nombre, uint32_t* tamanio) {
    int indice = directorio_buscar(nombre);
    if (indice == -1) return NULL;

    t_entrada_directorio* entrada = &directorio[indice];
    *tamanio = entrada->tamanio;
    void* contenido = malloc(entrada->tamanio > 0 ? entrada->tamanio : 1);   // un Checkpoint vacio es valido

    uint32_t tam_bloque = storage_config.tam_bloque;
    uint32_t leidos = 0;
    uint32_t bloque = entrada->primer_bloque;

    while (leidos < entrada->tamanio) {
        // La cadena tiene que apuntar siempre a un bloque de datos; si no, esta danada
        if (bloque < primer_bloque_datos || bloque >= storage_config.cant_bloques) {
            log_error(logger, "Cadena de la FAT invalida en el Checkpoint %s (bloque %u)", nombre, bloque);
            free(contenido);
            return NULL;
        }

        retardo_bloque();
        log_info(logger, "## Acceso Bloque - Checkpoint: %s - Bloque: %u", nombre, bloque);

        uint32_t a_copiar = entrada->tamanio - leidos;
        if (a_copiar > tam_bloque) a_copiar = tam_bloque;   // el ultimo bloque puede ir a medias
        memcpy((char*) contenido + leidos, (char*) volumen + (size_t) bloque * tam_bloque, a_copiar);
        leidos += a_copiar;

        if (leidos < entrada->tamanio) bloque = fat_leer(bloque);   // siguiente bloque de la cadena
    }
    return contenido;
}

// Un numero de bloque valido de la region de datos (corta la cadena si la FAT esta danada)
static bool es_bloque_de_datos(uint32_t bloque) {
    return bloque >= primer_bloque_datos && bloque < storage_config.cant_bloques;
}

// Requiere mutex_volumen tomado. Los bloques de un Checkpoint, en orden (como uintptr_t en la lista).
// Corta si la cadena es mas larga que el volumen: significa que la FAT tiene un ciclo.
static t_list* cadena_de(uint32_t primer_bloque) {
    t_list* cadena = list_create();
    uint32_t bloque = primer_bloque;
    while (es_bloque_de_datos(bloque) && list_size(cadena) < (int) storage_config.cant_bloques) {
        list_add(cadena, (void*)(uintptr_t) bloque);
        bloque = fat_leer(bloque);
    }
    return cadena;
}

static uint32_t bloque_en(t_list* cadena, int i) {
    return (uint32_t)(uintptr_t) list_get(cadena, i);
}

// Escribe 'tam' bytes en el bloque y completa con ceros el resto
static void escribir_bloque(const char* nombre, uint32_t bloque, const void* datos, uint32_t tam) {
    retardo_bloque();
    log_info(logger, "## Acceso Bloque - Checkpoint: %s - Bloque: %u", nombre, bloque);
    char* destino = (char*) volumen + (size_t) bloque * storage_config.tam_bloque;
    memcpy(destino, datos, tam);
    memset(destino + tam, 0, storage_config.tam_bloque - tam);
}

// Requiere mutex_volumen tomado. Crea el Checkpoint o reemplaza su contenido.
// Todas las verificaciones van ANTES de tocar el volumen: si falla, el Checkpoint anterior queda intacto.
t_resultado_checkpoint checkpoint_guardar(const char* nombre, const void* contenido, uint32_t tamanio) {
    log_info(logger, "## Solicitud Guardar Checkpoint: %s", nombre);
    if (strlen(nombre) == 0 || strlen(nombre) > 22) {   // 23 bytes con el '\0'
        log_error(logger, "## ERROR - Nombre invalido (1 a 22 caracteres) al intentar guardar: %s", nombre);
        return CHK_NOMBRE_INVALIDO;
    }

    uint32_t tam_bloque = storage_config.tam_bloque;
    uint32_t necesarios = (tamanio + tam_bloque - 1) / tam_bloque;
    if (necesarios == 0) necesarios = 1;   // un Checkpoint vacio igual ocupa un bloque

    // 1. Entrada de directorio: la que ya existe, o una libre
    int indice = directorio_buscar(nombre);
    bool existia = indice != -1;
    if (!existia) {
        indice = directorio_buscar_libre();
        if (indice == -1) {
            log_error(logger, "## ERROR - Directorio lleno al intentar guardar: %s", nombre);
            return CHK_DIRECTORIO_LLENO;
        }
    }

    // 2. Bloques: se reutilizan los del contenido anterior y se piden solo los que falten
    t_list* bloques = existia ? cadena_de(directorio[indice].primer_bloque) : list_create();
    uint32_t viejos = list_size(bloques);
    if (necesarios > viejos) {
        uint32_t faltan = necesarios - viejos;
        uint32_t* nuevos = malloc(faltan * sizeof(uint32_t));
        if (fat_buscar_libres(faltan, nuevos) < faltan) {
            log_error(logger, "## ERROR - Falta de espacio en FAT al intentar guardar: %s", nombre);
            free(nuevos);
            list_destroy(bloques);
            return CHK_SIN_ESPACIO;
        }
        for (uint32_t i = 0; i < faltan; i++) list_add(bloques, (void*)(uintptr_t) nuevos[i]);
        free(nuevos);
    }

    // ---- De aca en adelante se asienta en el Journal y luego se modifica el volumen ----

    // 1 REGISTRO EN EL JOURNAL
    uint32_t id_asiento = journal_iniciar_asiento();
    
    // 1.1 Registro entrada de Directorio
    journal_registrar_dir(id_asiento, indice, nombre, tamanio, bloque_en(bloques, 0));

    // 1.2 Registro modificaciones de la FAT
    for (int i = 0; i < necesarios; i++) {
        uint32_t siguiente = (i+1 < necesarios) ? bloque_en(bloques, i+1) : FAT_FIN;
        journal_registrar_fat(id_asiento, (bloque_en(bloques, i)), siguiente);
    }
    // Si el contenido nuevo es más chico, registro la liberación de los bloques que sobran
    for (int i = necesarios; i < viejos; i++) {
        journal_registrar_fat(id_asiento, bloque_en(bloques, i), FAT_LIBRE);
    }

    // 1.3 Registro el contenido de cada bloque (completando con ceros si el último es menor) 
    for (int i = 0; i < necesarios; i++) {
        uint32_t offset = i * tam_bloque;
        uint32_t a_copiar = (tamanio - offset > tam_bloque) ? tam_bloque : tamanio - offset;

        // Preparo el buffer de tam_bloque bytes (con relleno de ceros si corresponde)
        char buffer_bloque[tam_bloque];
        memcpy(buffer_bloque, (const char*) contenido + offset, a_copiar);
        memset(buffer_bloque + a_copiar, 0, tam_bloque - a_copiar);

        journal_registrar_write(id_asiento, bloque_en(bloques, i), buffer_bloque, tam_bloque);
    }

    // 1.4 COMMIT (espera retardo_commit, hace fflush y fsync)
    journal_commit_asiento(id_asiento);

    // 2 APLICACIÓN REAL EN EL VOLUMEN (filesystem)
    // 2.1 Escribimos los bloques de datos
    for (uint32_t i = 0; i < necesarios; i++) {
        uint32_t offset = i * tam_bloque;
        uint32_t a_copiar = (tamanio - offset > tam_bloque) ? tam_bloque : tamanio - offset;
        escribir_bloque(nombre, bloque_en(bloques, i), (const char*) contenido + offset, a_copiar);
    }

    // 2.2 Escribimos la cadena en la FAT: cada bloque apunta al siguiente y el ultimo a FAT_FIN
    for (uint32_t i = 0; i < necesarios; i++) {
        uint32_t siguiente = (i + 1 < necesarios) ? bloque_en(bloques, i + 1) : FAT_FIN;
        fat_escribir(bloque_en(bloques, i), siguiente);
    }

    // Si el contenido nuevo es mas chico, se liberan los bloques que sobran
    for (uint32_t i = necesarios; i < viejos; i++) {
        fat_escribir(bloque_en(bloques, i), FAT_LIBRE);
    }

    // 2.3 Escribimos la entrada de directorio
    directorio_escribir(indice, nombre, tamanio, bloque_en(bloques, 0));

    // 3 MARCAR COMO APLICADO EN EL JOURNAL
    journal_applied_asiento(id_asiento);

    list_destroy(bloques);

    log_info(logger, "## Guardado Checkpoint: %s - Tamaño: %u completada", nombre, tamanio);
    return CHK_OK;
}

// Requiere mutex_volumen tomado
t_resultado_checkpoint checkpoint_eliminar(const char* nombre) {
    log_info(logger, "## Solicitud Eliminacion Checkpoint: %s", nombre);

    int indice = directorio_buscar(nombre);
    if (indice == -1) {
        log_warning(logger, "No existe el Checkpoint %s", nombre);
        return CHK_NO_EXISTE;
    }

    uint32_t tamanio = directorio[indice].tamanio;
    uint32_t primer_bloque = directorio[indice].primer_bloque;

    // REGISTRO EN EL JOURNAL
    uint32_t id_asiento = journal_iniciar_asiento();

    // Registro que la entrada de directorio se libera
    journal_registrar_dir_libre(id_asiento, indice);

    // Leo la cadena para registrar cada liberación en la FAT
    t_list* bloques_a_liberar = cadena_de(primer_bloque);
    for (int i = 0 ; i < list_size(bloques_a_liberar); i++) {
        uint32_t b = bloque_en(bloques_a_liberar, i);
        journal_registrar_fat(id_asiento, b, FAT_LIBRE);
    }

    // COMMIT EN EL JOURNAL
    journal_commit_asiento(id_asiento);

    // APLICACIÓN REAL EN EL VOLUMEN (filesystem)

    // 2.1 Liberamos los bloques en la FAT
    for (int i = 0; i < list_size(bloques_a_liberar); i++) {
        uint32_t b = bloque_en(bloques_a_liberar, i);
        fat_escribir(b, FAT_LIBRE);
    }
    list_destroy(bloques_a_liberar);

    // Libero la entrada en el Directorio
    directorio_liberar(indice);

    // APPLIED EN EL JOURNAL
    journal_applied_asiento(id_asiento);

    log_info(logger, "## Eliminacion Checkpoint: %s - Tamaño: %u completada", nombre, tamanio);
    return CHK_OK;
}