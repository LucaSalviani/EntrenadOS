#ifndef CPU_MMU_H_
#define CPU_MMU_H_

#include <stdint.h>
#include <stdbool.h>
#include <utils/utils.h>
#include <commons/collections/list.h>
#include <utils/registros.h>
#include "cpu_instrucciones.h"

// Un pedazo de un acceso a memoria que cae dentro de UNA sola pagina
typedef struct {
    uint32_t dir_fisica;   // donde empieza en la memoria de la Placa
    uint32_t tamanio;      // cuantos bytes
} t_tramo;

typedef enum {
    MMU_OK,           // se tradujo todo el rango
    MMU_PAGE_FAULT,   // alguna pagina no esta en la memoria de la Placa
    MMU_ERROR         // fallo la comunicacion con la Placa
} t_resultado_mmu;

/**
 * @brief MMU: traduce el rango logico [dir_logica, dir_logica + tamanio) a una lista
 *        de tramos fisicos, uno por cada pagina involucrada. Le pide a la Placa el
 *        marco de cada pagina (esas paginas quedan lockeadas en la Placa).
 *
 *        nro_pagina     = dir_logica / tam_pagina
 *        desplazamiento = dir_logica % tam_pagina
 *        dir_fisica     = marco * tam_pagina + desplazamiento
 *
 * @param socket_placa:      socket ya conectado a la Placa
 * @param jid:               Job que accede
 * @param dir_logica:        direccion logica donde empieza el acceso
 * @param tamanio:           cantidad de bytes a acceder
 * @param tam_pagina:        tamanio de pagina de la Placa, en bytes
 * @param tramos:            lista (t_list de t_tramo*) donde se agregan los tramos
 * @param paginas_lockeadas: se pone en true si se obtuvo al menos un marco (hay que deslockear)
 * @param pagina_fault:      si devuelve MMU_PAGE_FAULT, el numero de pagina que falto
 * @param logger:            logger del Core (loguea el Page Fault)
 * @return t_resultado_mmu
 *
 * @example t_list *tramos = list_create();
 *          if (mmu_traducir(socket_placa, jid, registros.P0, 12, tam_pagina, tramos, &lock, &pf, logger) == MMU_OK) { ... }
 *          list_destroy_and_destroy_elements(tramos, free);
 */
t_resultado_mmu mmu_traducir(int socket_placa, uint32_t jid, uint32_t dir_logica, uint32_t tamanio,
                             uint32_t tam_pagina, t_list *tramos, bool *paginas_lockeadas,
                             uint32_t *pagina_fault, t_log *logger);


/**
 * @brief Le avisa a la Placa que libere el lockeo de todas las paginas del Job.
 *        Se llama al terminar cada instruccion que uso memoria, o al devolver el
 *        Job al Planificador (por ejemplo por un Page Fault).
 *
 * @example deslockear_paginas(socket_placa, jid, logger);
 */
void deslockear_paginas(int socket_placa, uint32_t jid, t_log *logger);


/**
 * @brief Lee de la Placa los bytes de todos los tramos y los junta en destino.
 *        Loguea "## JID: X - Acción: Lectura - Dirección Física: D - Tamaño: T" por tramo.
 *
 * @param destino: donde se dejan los bytes leidos (tiene que tener lugar para la suma de los tramos)
 * @return true si salio bien
 *
 * @example uint32_t e1; mmu_leer(socket_placa, jid, tramos, &e1, logger);
 */
bool mmu_leer(int socket_placa, uint32_t jid, t_list *tramos, void *destino, t_log *logger);

/**
 * @brief Escribe en la Placa los bytes de origen, repartidos en los tramos.
 *        Loguea "## JID: X - Acción: Escritura - Dirección Física: D - Tamaño: T" por tramo.
 *
 * @return true si salio bien
 *
 * @example uint32_t e3 = 22; mmu_escribir(socket_placa, jid, tramos, &e3, logger);
 */
bool mmu_escribir(int socket_placa, uint32_t jid, t_list *tramos, const void *origen, t_log *logger);

/**
 * @brief Ejecuta FORWARD, BACKWARD o UPDATE: traduce todas las direcciones, carga los E
 *        que la instruccion consume, calcula y escribe en memoria solo los E modificados.
 *
 * @return EXEC_OK, EXEC_PAGE_FAULT (pagina_fault tiene la pagina) o EXEC_ERROR
 *
 * @example resultado = ejecutar_entrenamiento(instr, &registros, jid, socket_placa, tam_pagina, &pf, logger);
 */
t_resultado_execute ejecutar_entrenamiento(t_instruccion *instr, t_registros_core *registros, uint32_t jid,
                                           int socket_placa, uint32_t tam_pagina, uint32_t *pagina_fault, t_log *logger);


/**
 * @brief Ejecuta LOAD_BATCH, LABEL o REPORT: traduce el rango [dir_logica, tamanio) a tramos
 *        fisicos y se los manda al Planificador junto con el contexto (con el PC ya sumado).
 *        Las paginas quedan lockeadas: las deslockea el Planificador al terminar el servicio.
 *
 * @return EXEC_BLOQUEADO (enviado, hay que soltar el Core), EXEC_PAGE_FAULT o EXEC_ERROR
 */
t_resultado_execute ejecutar_syscall_memoria(t_instruccion *instr, t_registros_core *registros, uint32_t jid,
                                             int socket_planificador, int socket_placa, uint32_t tam_pagina,
                                             uint32_t *pagina_fault, t_log *logger);
#endif // CPU_MMU_H_