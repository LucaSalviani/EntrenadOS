#ifndef CORE_CONEXIONES_H_
#define CORE_CONEXIONES_H_

#include <utils/utils.h>
#include "core_config.h"

/**
 * @brief Conecta el Core al Planificador y realiza el handshake de identificacion.
 *
 * @return int: socket conectado, -1 si fallo la conexion o el handshake
 */
int conectar_planificador(t_config_core *config, t_log *logger);

/**
 * @brief Conecta el Core a la Placa y realiza el handshake de identificacion.
 *
 * @return int: socket conectado, -1 si fallo la conexion o el handshake
 */
int conectar_placa(t_config_core *config, t_log *logger);

/**
 * @brief Envia un paquete de prueba serializado (un string + un numero) usando
 *        OP_MENSAJE_PRUEBA, y loguea la respuesta (OP_RESPUESTA_PRUEBA).
 *        Sirve para el socket de Planificador o el de Placa indistintamente,
 *        ya que ambos usan el mismo protocolo de prueba para este checkpoint.
 *
 * @param socket: socket ya conectado y con el handshake ya hecho
 * @param nombre_destino: nombre del modulo destino, solo para loguear (ej: "Placa")
 */
void enviar_paquete_prueba(int socket, char *nombre_destino, t_log *logger);

#endif // CORE_CONEXIONES_H_