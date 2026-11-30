#ifndef PLANIFICADOR_CONFIG_H
#define PLANIFICADOR_CONFIG_H

//#include "/home/utnso/tp-2026-2c-la-resistencia-de-so/utils/src/utils/utils.h" Es una ruta absoluta, solo funciona para esa ruta en especifico, si probamos el tp en otra pc con otro path se rompe
#include <utils/utils.h> //arregla lo  de arriba

typedef struct{
    char* puerto_escucha;
    char* ip_placa;
    char* puerto_placa;
    char* ip_storage;
    char* puerto_storage;
    char* log_level;
    char* algoritmo_planificacion;
    int rr_quantum;
    int estimacion_inicial;
    double hrrn_alfa;
    int grado_multiprogramacion;
    char* path_datos;
    int retardo_loader;
    char* path_reportes;
}t_config_planificador;

void inicializar_config_planificador(void* module_config, t_config* config);
void destruir_config_planificador(t_config_planificador* config);

#endif // PLANIFICADOR_CONFIG_H