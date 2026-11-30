#ifndef JOURNAL_H
#define JOURNAL_H

// Estructura para representar un Asiento en memoria durante el Recovery
typedef struct {
    uint32_t id;
    bool commited;
    bool applied;
    t_list* operaciones; // Lista de strings con las líneas de OP_*
} t_asiento_recovery;

// Inicialización y cierre del archivo journal
void journal_init(void);
void journal_destroy(void);

// Ciclo de vida del asiento
uint32_t journal_iniciar_asiento(void);
void journal_commit_asiento(uint32_t id);
void journal_applied_asiento(uint32_t id);
void journal_persistir_linea(const char* linea);

// Operaciones dentro del asiento
void journal_registrar_dir(uint32_t id, int indice, const char* nombre, uint32_t tamanio, uint32_t primer_bloque);
void journal_registrar_dir_libre(uint32_t id, int indice);
void journal_registrar_fat(uint32_t id, uint32_t entrada, uint32_t valor);
void journal_registrar_write(uint32_t id, uint32_t bloque, const void* datos, uint32_t tamanio);



#endif // JOURNAL_H