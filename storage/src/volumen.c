#include "include/gestor.h"

void* volumen;                      // el archivo entero, mapeado en memoria
t_superbloque* superbloque;
uint32_t* fat;
t_entrada_directorio* directorio;
uint32_t bloques_fat, primer_bloque_dir, primer_bloque_datos, cant_entradas_dir;
pthread_mutex_t mutex_volumen;

void retardo_bloque(void) {
    uint32_t ms = storage_config.retardo_acceso_bloque;
    struct timespec espera = { ms / 1000, (ms % 1000) * 1000000L };
    nanosleep(&espera, NULL);
}

static size_t tam_volumen(void) {
    return (size_t) storage_config.cant_bloques * storage_config.tam_bloque;
}

// Donde empieza cada region, en numero de bloque
static void calcular_regiones(void) {
    uint32_t tam_bloque = storage_config.tam_bloque;
    uint32_t bytes_fat = storage_config.cant_bloques * sizeof(uint32_t);

    bloques_fat         = (bytes_fat + tam_bloque - 1) / tam_bloque;   // redondeo hacia arriba
    primer_bloque_dir   = 1 + bloques_fat;                             // el bloque 0 es el superbloque
    primer_bloque_datos = primer_bloque_dir + storage_config.bloques_directorio;
    cant_entradas_dir   = storage_config.bloques_directorio * tam_bloque / sizeof(t_entrada_directorio);

    superbloque = volumen;
    fat         = (uint32_t*) ((char*) volumen + 1 * tam_bloque);
    directorio  = (t_entrada_directorio*) ((char*) volumen + primer_bloque_dir * tam_bloque);
}

// El archivo recien creado ya esta todo en ceros (ftruncate): eso deja la FAT libre,
// el directorio con todas sus entradas libres y el padding del superbloque.
// Solo falta escribir el superbloque y marcar los bloques reservados.
static void formatear(void) {
    memcpy(superbloque->firma, FIRMA_FS, 11);
    superbloque->tam_bloque         = storage_config.tam_bloque;
    superbloque->cant_bloques       = storage_config.cant_bloques;
    superbloque->bloques_directorio = storage_config.bloques_directorio;

    for (uint32_t b = 0; b < primer_bloque_datos; b++) {
        fat[b] = FAT_RESERVADO;    // superbloque, FAT y directorio nunca se consideran libres
    }

    msync(volumen, tam_volumen(), MS_SYNC);   // que quede en disco ya
    log_info(logger, "Volumen formateado: %u bloques de %u bytes (FAT: %u bloques, directorio: %u bloques, %u entradas)",
             storage_config.cant_bloques, storage_config.tam_bloque, bloques_fat,
             storage_config.bloques_directorio, cant_entradas_dir);
}

// El volumen ya existia: comprobar que sea un FAT32_TRAIN con el mismo formato del config
static void validar(void) {
    if (memcmp(superbloque->firma, FIRMA_FS, 11) != 0) {
        log_error(logger, "El archivo del volumen no es un filesystem FAT32_TRAIN");
        exit(EXIT_FAILURE);
    }
    if (superbloque->tam_bloque != storage_config.tam_bloque ||
        superbloque->cant_bloques != storage_config.cant_bloques ||
        superbloque->bloques_directorio != storage_config.bloques_directorio) {
        log_error(logger, "El volumen existente no coincide con el config (borrarlo para reformatear)");
        exit(EXIT_FAILURE);
    }
    log_info(logger, "Volumen existente cargado: %u bloques de %u bytes",
             superbloque->cant_bloques, superbloque->tam_bloque);
}

void volumen_init(void) {
    mkdir(storage_config.path_storage, 0755);   // si ya existe, falla sin hacer nada
    char* path = string_from_format("%s/fat32_train.bin", storage_config.path_storage);

    bool existia = access(path, F_OK) == 0;
    int fd = open(path, O_RDWR | O_CREAT, 0644);
    if (fd == -1) {
        log_error(logger, "No se pudo abrir el volumen en %s", path);
        exit(EXIT_FAILURE);
    }

    if (!existia) {
        if (ftruncate(fd, tam_volumen()) == -1) {   // archivo nuevo, todo en ceros
            log_error(logger, "No se pudo dimensionar el volumen en %s", path);
            exit(EXIT_FAILURE);
        }
    } else {
        struct stat info;
        fstat(fd, &info);
        if ((size_t) info.st_size != tam_volumen()) {   // si no, mmap se pasaria del final del archivo
            log_error(logger, "El volumen mide %ld bytes y el config pide %zu", (long) info.st_size, tam_volumen());
            exit(EXIT_FAILURE);
        }
    }

    volumen = mmap(NULL, tam_volumen(), PROT_READ | PROT_WRITE, MAP_SHARED, fd, 0);
    close(fd);   // el mapeo sigue vivo aunque se cierre el descriptor
    free(path);
    if (volumen == MAP_FAILED) {
        log_error(logger, "No se pudo mapear el volumen");
        exit(EXIT_FAILURE);
    }

    calcular_regiones();
    if (existia) validar();
    else formatear();

    pthread_mutex_init(&mutex_volumen, NULL);
}