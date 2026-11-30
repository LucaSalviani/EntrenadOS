#ifndef VOLUMEN_H_
#define VOLUMEN_H_

#define FIRMA_FS       "FAT32_TRAIN"
#define FAT_MASCARA    0x0FFFFFFF   // solo valen los 28 bits bajos de cada entrada
#define FAT_LIBRE      0x00000000   // bloque libre
#define FAT_RESERVADO  0x0FFFFFFE   // bloque reservado: nunca se considera libre
#define FAT_FIN        0x0FFFFFFF   // ultimo bloque de un Checkpoint

// Bloque 0, con los campos pegados (23 bytes) y el resto del bloque en 0
typedef struct __attribute__((packed)) {
    char     firma[11];
    uint32_t tam_bloque;
    uint32_t cant_bloques;
    uint32_t bloques_directorio;
} t_superbloque;

// Una entrada del directorio: 32 bytes
typedef struct __attribute__((packed)) {
    uint8_t  estado;          // 0 libre, 1 ocupada
    char     nombre[23];
    uint32_t tamanio;
    uint32_t primer_bloque;
} t_entrada_directorio;

_Static_assert(sizeof(t_superbloque) == 23, "t_superbloque tiene que medir 23 bytes");
_Static_assert(sizeof(t_entrada_directorio) == 32, "t_entrada_directorio tiene que medir 32 bytes");

// El volumen entero, mapeado en memoria, y sus regiones
extern void* volumen;
extern t_superbloque* superbloque;
extern uint32_t* fat;
extern t_entrada_directorio* directorio;
extern uint32_t bloques_fat, primer_bloque_dir, primer_bloque_datos, cant_entradas_dir;
extern pthread_mutex_t mutex_volumen;   // protege fat, directorio y bloques de datos

void volumen_init(void);   // crea y formatea el volumen, o lo abre si ya existe
void retardo_bloque(void); // espera RETARDO_ACCESO_BLOQUE ms (un acceso a un bloque)

#endif // VOLUMEN_H_