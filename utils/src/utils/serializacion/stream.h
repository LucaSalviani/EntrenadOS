#ifndef STREAM_H_
#define STREAM_H_

#include <errno.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/socket.h>
#include "buffer.h"
#include "../registros.h"


/**
 * Protocolo de mensajes entre modulos:
 *
 *   [ header : uint8_t ][ size : uint32_t ][ payload : size bytes ]
 *
 * El header identifica el tipo de mensaje.
 * El size puede ser 0 si el mensaje no lleva payload.
 */

// ---------------------------------------------------------------------------
// Op-codes
// ---------------------------------------------------------------------------
typedef enum {
    // ------------------------------------------------------------------
    // Handshakes de conexion inicial (Checkpoint 1)
    // Cada modulo se identifica al conectarse a otro enviando su handshake.
    // ------------------------------------------------------------------
    HANDSHAKE_planificador,
    HANDSHAKE_core,
    HANDSHAKE_placa,
    HANDSHAKE_storage,
    HANDSHAKE_ok,
    HANDSHAKE_error,
    
    // ------------------------------------------------------------------
    // Mensaje de prueba generico (Checkpoint 1)
    // Se usa despues del handshake para demostrar el envio/recepcion de
    // un paquete de mensajes serializado, tal como pide el enunciado.
    // ------------------------------------------------------------------
    OP_MENSAJE_PRUEBA,        // Core -> Planificador/Placa (string + numero, de prueba)
    OP_RESPUESTA_PRUEBA,      // Planificador/Placa -> Core

    // ------------------------------------------------------------------
    // Core <-> Planificador (Checkpoint 2+)
    // ------------------------------------------------------------------
    OP_EJECUTAR_JOB,          // Planificador -> Core (envia JID + contexto de ejecucion)
    OP_JOB_DESALOJADO,        // Core -> Planificador (fin de quantum, RR)
    OP_JOB_BLOQUEADO,         // Core -> Planificador (syscall bloqueante: JID + contexto)
    OP_JOB_PAGE_FAULT,        // Core -> Planificador (JID + contexto, sin actualizar PC)
    OP_SYS_EXIT,         // Core -> Planificador (EXIT)
    OP_INTERRUPCION,          // Planificador -> Core
    OP_SYSCALL_OK,            // Planificador -> Core (syscall no bloqueante resuelta, sigue ejecutando)
    OP_JOB_ABORTADO,          // Planificador -> Core (el Job fue finalizado: soltarlo y esperar el proximo)

    // Syscalls que llegan del Core (Checkpoint 2+)
    OP_SYS_INIT_JOB,          // no bloquea
    OP_SYS_ALLOC,              // no bloquea
    OP_SYS_FREE,               // no bloquea
    OP_SYS_LOAD_BATCH,         // bloquea (Servicio Loader)
    OP_SYS_LABEL,               // bloquea (Servicio Labeler)
    OP_SYS_REPORT,              // bloquea (Servicio Logger)
    OP_SYS_SAVE_CHECKPOINT,    // bloquea (Storage)
    OP_SYS_LOAD_CHECKPOINT,    // bloquea (Storage)
    OP_SYS_DELETE_CHECKPOINT,  // bloquea (Storage)

    // ------------------------------------------------------------------
    // Core <-> Placa (Checkpoint 2+/3+)
    // ------------------------------------------------------------------
    OP_FETCH_INSTRUCCION,     // Core -> Placa (JID + Program Counter)
    OP_RESPUESTA_FETCH,       // Placa -> Core (instruccion)
    OP_OBTENER_MARCO,         // Core -> Placa (traduccion de direccion logica a fisica)
    OP_RESPUESTA_MARCO,       // Placa -> Core
    OP_LEER_MEMORIA,          // Core -> Placa
    OP_ESCRIBIR_MEMORIA,      // Core -> Placa
    OP_RESPUESTA_MEMORIA,     // Placa -> Core
    OP_DESLOCKEAR_PAGINAS,    // Core/Planificador -> Placa
    OP_PAGE_FAULT,            // Placa -> Core (la pagina existe pero no esta en memoria)

    // ------------------------------------------------------------------
    // Planificador <-> Placa (Checkpoint 2+/3+)
    // ------------------------------------------------------------------
    OP_CREAR_JOB,              // Planificador -> Placa
    OP_FINALIZAR_JOB,          // Planificador -> Placa
    OP_PLACA_ALLOC,            // Planificador -> Placa
    OP_PLACA_FREE,             // Planificador -> Placa
    OP_PLACA_OK,               // Placa -> Planificador (respuesta generica de ok)
    OP_PLACA_ERROR,            // Placa -> Planificador
    OP_CARGAR_PAGINA,         // Planificador -> Placa (JID + nro_pagina): cargar la pagina pedida

    // ------------------------------------------------------------------
    // Planificador <-> Storage (Checkpoint 3+/4+)
    // ------------------------------------------------------------------
    OP_GUARDAR_CHECKPOINT,       // Planificador -> Storage
    OP_CARGAR_CHECKPOINT,        // Planificador -> Storage
    OP_ELIMINAR_CHECKPOINT,      // Planificador -> Storage
    OP_STORAGE_OK,                 // Storage -> Planificador
    OP_STORAGE_ERROR,              // Storage -> Planificador
} t_op_code;


// ---------------------------------------------------------------------------
// Envio
// ---------------------------------------------------------------------------

/**
 * @brief Envia header + buffer serializado por el socket.
 *
 * @example stream_send(fd, HANDSHAKE_core, miBuffer);
 */
void stream_send(int socket, t_op_code header, t_buffer *buffer);

/**
 * @brief Envia solo un header sin payload. Util para handshakes y confirmaciones
 *
 * @example stream_send_empty(fd, HANDSHAKE_ok);
 */
void stream_send_empty(int socket, t_op_code header);

// ---------------------------------------------------------------------------
// Recepcion
// ---------------------------------------------------------------------------

/**
 * @brief Recibe el header del proximo mensaje (bloqueante).
 *        Retorna -1 si el cliente se desconecto.
 *
 * @example t_op_code op = stream_recv_header(fd);
 */
int stream_recv_header(int socket);

/**
 * @brief Recibe el payload en el buffer destino.
 *        Llamar siempre despues de stream_recv_header cuando hay payload.
 *
 * @example stream_recv_buffer(fd, miBuffer);
 */
void stream_recv_buffer(int socket, t_buffer *dest);

/**
 * @brief Recibe y descarta el payload.
 *        Para mensajes donde solo importa el header.
 *
 * @example stream_recv_empty(fd);
 */
void stream_recv_empty(int socket);

#endif // STREAM_H_