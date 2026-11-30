#ifndef PLACA_H
#define PLACA_H

#define DIR_LOGICA_INVALIDA UINT32_MAX   // nunca es una dirección real: indica que el ALLOC falló
#define MARCO_PAGE_FAULT -1   // la página existe pero no está en memoria
#define MARCO_INVALIDO   -2   // la página no existe o fue liberada

typedef struct{
    uint32_t marco;     // Número de marco físico en RAM
    bool presencia;     // 1 en RAM, 0 en Offload
    bool modificado;    // Bit M parra algoritmo Clock-M
    bool usado;         // Bit U parra algoritmo Clock-M
    bool lockeado;      
    bool asignado;
    uint64_t ultimo_uso;
    uint32_t slot_offload;
    bool en_offload;   // true si alguna vez se bajó al Offload; si no, su contenido son ceros
} t_entrada_pagina;

typedef struct{
    uint32_t jid;
    t_list* instrucciones;
    t_list* tabla_paginas;
    t_list* asignaciones;
} t_job_placa;

typedef struct{
    uint32_t numero_pagina;
    bool libre;
    uint32_t jid;
} t_marco;

typedef struct{
    uint32_t pagina_inicio;
    uint32_t cant_paginas;
    uint32_t tamanio;
} t_asignacion;

extern t_log* logger;
extern t_config_placa placa_config;
extern pthread_mutex_t mutex_memoria;
extern void* memoria;

extern t_marco* marcos;
extern uint32_t cant_marcos;

#endif // PLACA_H