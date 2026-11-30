#include "include/gestor.h"
#include <ctype.h>

static void comando_info(void) {
    printf("Firma:               %.11s\n", superbloque->firma);
    printf("Tamaño de bloque:    %u bytes\n", superbloque->tam_bloque);
    printf("Cantidad de bloques: %u\n", superbloque->cant_bloques);
    printf("Bloques directorio:  %u\n", superbloque->bloques_directorio);
    printf("Regiones: FAT [1-%u] - Directorio [%u-%u] - Datos [%u-%u]\n",
           bloques_fat, primer_bloque_dir, primer_bloque_datos - 1,
           primer_bloque_datos, superbloque->cant_bloques - 1);
}

static void comando_ls(void) {
    pthread_mutex_lock(&mutex_volumen);
    uint32_t entradas_por_bloque = storage_config.tam_bloque / sizeof(t_entrada_directorio);
    int ocupadas = 0;
    for (uint32_t i = 0; i < cant_entradas_dir; i++) {
        if (i % entradas_por_bloque == 0) retardo_bloque();
        t_entrada_directorio* e = &directorio[i];
        if (e->estado != 1) continue;
        printf("[%3u] %-22.23s  Tamaño: %6u bytes  Bloque inicial: %u\n",
               i, e->nombre, e->tamanio, e->primer_bloque);
        ocupadas++;
    }
    pthread_mutex_unlock(&mutex_volumen);
    printf("%d Checkpoint(s)\n", ocupadas);
}

static void comando_cat(char* nombre, uint32_t cant_bytes) {
    pthread_mutex_lock(&mutex_volumen);
    uint32_t tamanio = 0;
    uint8_t* contenido = checkpoint_leer(nombre, &tamanio);
    pthread_mutex_unlock(&mutex_volumen);

    if (contenido == NULL) {
        printf("No existe el Checkpoint %s (o su cadena de la FAT esta danada)\n", nombre);
        return;
    }
    if (cant_bytes > tamanio) cant_bytes = tamanio;
    for (uint32_t i = 0; i < cant_bytes; i++) printf("%02X ", contenido[i]);
    printf("\n");
    free(contenido);
}

// "A1B2C3" -> {0xA1, 0xB2, 0xC3}. Devuelve la cantidad de bytes, o -1 si no es hexa valido o pasa de 20 bytes
static int parsear_hexa(const char* texto, uint8_t* bytes) {
    size_t largo = strlen(texto);
    if (largo == 0 || largo % 2 != 0 || largo / 2 > 20) return -1;
    for (size_t i = 0; i < largo; i++) {
        if (!isxdigit((unsigned char) texto[i])) return -1;   // strtol aceptaria "+1" o "-1"
    }
    for (size_t i = 0; i < largo / 2; i++) {
        char par[3] = { texto[2 * i], texto[2 * i + 1], '\0' };
        bytes[i] = (uint8_t) strtol(par, NULL, 16);
    }
    return largo / 2;
}

static void comando_write(char* nombre, char* hexa) {
    uint8_t bytes[20];
    int cant = parsear_hexa(hexa, bytes);
    if (cant == -1) {
        printf("Contenido invalido: hasta 20 bytes en hexadecimal (ej: A1B2C3)\n");
        return;
    }
    pthread_mutex_lock(&mutex_volumen);
    t_resultado_checkpoint r = checkpoint_guardar(nombre, bytes, cant);
    pthread_mutex_unlock(&mutex_volumen);
    if (r == CHK_OK) printf("OK\n");
    else printf("No se pudo guardar %s (ver log)\n", nombre);
}

static void comando_rm(char* nombre) {
    pthread_mutex_lock(&mutex_volumen);
    t_resultado_checkpoint r = checkpoint_eliminar(nombre);
    pthread_mutex_unlock(&mutex_volumen);
    if (r == CHK_OK) printf("OK\n");
    else printf("No existe el Checkpoint %s\n", nombre);
}

void* consola(void* arg) {
    while (1) {
        char* linea = readline("storage> ");
        if (linea == NULL) break;                    // EOF (Ctrl+D)
        string_trim(&linea);
        if (string_is_empty(linea)) { free(linea); continue; }
        add_history(linea);

        char** tokens = string_split(linea, " ");
        int cant = string_array_size(tokens);

        if (cant == 0) {
            // linea con solo separadores: no hay comando
        } else if (strcasecmp(tokens[0], "INFO") == 0) {
            comando_info();
        } else if (strcasecmp(tokens[0], "LS") == 0) {
            comando_ls();
        } else if (strcasecmp(tokens[0], "CAT") == 0 && cant == 3) {
            comando_cat(tokens[1], (uint32_t) atoi(tokens[2]));
        } else if (strcasecmp(tokens[0], "WRITE") == 0 && cant == 3) {
            comando_write(tokens[1], tokens[2]);
        } else if (strcasecmp(tokens[0], "RM") == 0 && cant == 2) {
            comando_rm(tokens[1]);
        } else {
            printf("Comandos: INFO | LS | CAT <nombre> <cantBytes> | WRITE <nombre> <hexa> | RM <nombre>\n");
        }

        string_array_destroy(tokens);
        free(linea);
    }
    return NULL;
}