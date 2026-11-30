#ifndef CPU_HELPER_H_
#define CPU_HELPER_H_

#include <stdbool.h>
#include <stdint.h>
#include <utils/utils.h>
#include <utils/registros.h>
#include "cpu_instrucciones.h"

bool recibir_job(int socket_planificador, uint32_t *jid, t_registros_core *registros, t_log *logger);
/**
 * @brief Le avisa al Planificador que el Job termino (syscall EXIT).
 *        Le manda el JID y el contexto actualizado. No espera respuesta:
 *        despues de esto el Core queda libre y debe esperar el proximo Job.
 *
 * @param socket_planificador: socket ya conectado al Planificador
 * @param jid:                 Job que termino
 * @param registros:           contexto de ejecucion del Job al terminar
 *
 * @example enviar_exit(socket_planificador, jid, &registros);
 */
void enviar_exit(int socket_planificador, uint32_t jid, t_registros_core *registros);

/**
 * @brief Check Interrupt: mira si el Planificador mando una interrupcion para
 *        el Job que se esta ejecutando, SIN esperar si no hay nada (no bloquea).
 *        Si la interrupcion es para otro Job (una vieja), la ignora.
 *        Loguea "## Interrupción recibida" cuando corresponde.
 *
 * @param socket_planificador: socket ya conectado al Planificador
 * @param jid:                 Job que se esta ejecutando
 * @param logger:              logger del Core
 * @return true si llego una interrupcion para `jid`, false si no
 *
 * @example if (hay_interrupcion(socket_planificador, jid, logger)) { ... }
 */
bool hay_interrupcion(int socket_planificador, uint32_t jid, t_log *logger);

/**
 * @brief Devuelve el Job al Planificador por una interrupcion (fin de quantum).
 *        Le manda el JID y el contexto actualizado. No espera respuesta.
 *
 * @param socket_planificador: socket ya conectado al Planificador
 * @param jid:                 Job que se desaloja
 * @param registros:           contexto de ejecucion del Job (con el PC ya avanzado)
 *
 * @example enviar_desalojo(socket_planificador, jid, &registros);
 */
void enviar_desalojo(int socket_planificador, uint32_t jid, t_registros_core *registros);

/**
 * @brief Espera la respuesta del Planificador a una syscall. Si mientras tanto
 *        llega una interrupcion para este Job, la anota en `interrupcion_pendiente`
 *        (y loguea "## Interrupción recibida") para atenderla en el Check Interrupt.
 *
 * @param socket_planificador:    socket ya conectado al Planificador
 * @param jid:                    Job que hizo la syscall
 * @param interrupcion_pendiente: se pone en true si llega una interrupcion para `jid`
 * @param respuesta:              si no es NULL, recibe el contenido de la respuesta
 *                                (liberar con buffer_destroy); puede ser NULL si no interesa
 * @param logger:                 logger del Core
 * @return int: OP_SYSCALL_OK, OP_JOB_ABORTADO, o -1 si se perdio la conexion
 *
 * @example int op = esperar_respuesta_syscall(socket_planificador, jid, &pendiente, NULL, logger);
 */
int esperar_respuesta_syscall(int socket_planificador, uint32_t jid, bool *interrupcion_pendiente, t_buffer **respuesta, t_log *logger);

/**
 * @brief Resuelve una syscall que NO libera el Core: se la manda al Planificador,
 *        espera su respuesta y el Job sigue ejecutando. Hoy: INIT_JOB.
 *
 * @param instr:                  instruccion decodificada (la syscall)
 * @param jid:                    Job que la solicito
 * @param interrupcion_pendiente: ver esperar_respuesta_syscall
 * @param socket_planificador:    socket ya conectado al Planificador
 * @param logger:                 logger del Core
 * @return true si el Job sigue ejecutando (hay que sumar 1 al PC);
 *         false si hay que soltar el Job (se perdio la conexion o fue abortado)
 *
 * @example if (ejecutar_syscall(instr, jid, &pendiente, socket_planificador, logger)) registros.PC++;
 */
bool ejecutar_syscall(t_instruccion *instr, t_registros_core *registros, uint32_t jid, bool *interrupcion_pendiente, int socket_planificador, t_log *logger);

/** @brief Devuelve el Job al Planificador por Page Fault: [jid][contexto][nro_pagina], sin haber sumado el PC. */
void enviar_page_fault(int socket_planificador, uint32_t jid, t_registros_core *registros, uint32_t nro_pagina);
#endif // CPU_HELPER_H_