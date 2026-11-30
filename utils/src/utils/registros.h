#ifndef REGISTROS_H_
#define REGISTROS_H_

#include <stdint.h>

/**
 * Contexto de ejecucion de un Job (registros del Core).
 * Todos los registros son de 4 bytes (uint32_t), inicializados en 0
 * al momento de crear el Job.
 *
 * Este contexto se envia al Core al ponerlo a ejecutar (OP_EJECUTAR_JOB)
 * y el Core lo devuelve actualizado al liberarlo (syscall bloqueante,
 * page fault, fin de quantum o fin del Job).
 */
typedef struct {
    uint32_t PC; // Program Counter: proxima instruccion a ejecutar

    // Direcciones logicas de memoria
    uint32_t P0;
    uint32_t P1;
    uint32_t P2;
    uint32_t P3;
    uint32_t P4;
    uint32_t P5;

    // Registros numericos de proposito general
    uint32_t AX;
    uint32_t BX;
    uint32_t CX;
    uint32_t DX;

    // Operandos de las instrucciones de entrenamiento (FORWARD/BACKWARD/UPDATE)
    uint32_t E1;
    uint32_t E2;
    uint32_t E3;
} t_registros_core;

#endif // REGISTROS_H_S