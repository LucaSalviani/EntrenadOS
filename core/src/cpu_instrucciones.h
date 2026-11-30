#ifndef CPU_INSTRUCCIONES_H
#define CPU_INSTRUCCIONES_H

#include <stdint.h>
#include <string.h>
#include <commons/string.h>
#include <utils/utils.h>


typedef enum {
    INSTR_DESCONOCIDA = -1, 
    // CP2: Instrucciones básicas
    INSTR_NOOP,
    INSTR_SET,
    INSTR_SUM,
    INSTR_SUB,
    INSTR_JNZ,
    // CP2: Syscalls
    INSTR_INIT_JOB,
    INSTR_EXIT,
    // CP3: Instrucciones avanzadas
    INSTR_FORWARD,
    INSTR_BACKWARD,
    INSTR_UPDATE,
    // CP3: Syscalls avanzadas
    INSTR_ALLOC,
    INSTR_FREE,
    INSTR_LOAD_BATCH,
    INSTR_LABEL,
    INSTR_REPORT,
    INSTR_SAVE_CHECKPOINT,
    INSTR_LOAD_CHECKPOINT,
    INSTR_DELETE_CHECKPOINT
} t_tipo_instruccion;

//Estructura de instruccion decodificada
typedef struct {
    t_tipo_instruccion tipo;    
    char *parametros[4];        //Punteros a los hasta 4 parámetros (máx)
    int cant_parametros;        
} t_instruccion;

typedef enum {
    EXEC_OK,                    // CP2: instruccion normal, continuar ciclo e incrementar PC
    EXEC_PC_MODIFICADO,         // CP2: la instruccion modifico el PC (ej: JNZ salto), NO incrementar PC
    EXEC_ERROR,                 // Error en parámetros o registro inexistente
    EXEC_SYSCALL,               // CP2: syscall que no libera el Core (ej: INIT_JOB); la resuelve el main con el Planificador
    EXEC_EXIT,                  // La instruccion fue EXIT, el Job termino y hay que avisarle al planificador
    EXEC_PAGE_FAULT,            // CP3: una pagina no esta en la Placa; hay que devolver el Job al Planificador sin sumar el PC
    EXEC_BLOQUEADO              // CP3: syscall bloqueante (LOAD_BATCH/LABEL/REPORT): ya se le aviso al Planificador, hay que soltar el Core

} t_resultado_execute;


//Declaracion de las funciones involucradas en el proceso de Fetc->Decode->Execute, parece larguero pero por que hay mucho briefieng 

/**
     * @brief Le pide a la Placa la instruccion numero `pc` del Job `jid`.
     *        Loguea el FETCH obligatorio ("## JID: x - FETCH - Program Counter: y").
     *
     * @param socket_placa: socket ya conectado a la Placa
     * @param jid:          Job al que pertenece la instruccion
     * @param pc:           numero de instruccion a buscar (registros.PC)
     * @param logger:       logger del Core
     * @return char*: texto de la instruccion (ej: "SET AX 6"), reservado con malloc.
     *         El llamador debe liberarlo con free(). NULL si la Placa respondio
     *         algo inesperado o se corto la conexion.
     *
     * @example char *linea = fetch(socket_placa, jid, registros.PC, logger);
 */
char *fetch(int socket_placa, uint32_t jid, uint32_t pc, t_log *logger);


/**
     * @brief Convierte el nombre de una instruccion en su valor del enum.
     *
     * @param instruccion_str: nombre solo, sin parametros (ej: "SET")
     * @return t_tipo_instruccion: el tipo, o INSTR_DESCONOCIDA si el nombre es NULL
     *         o no existe. Distingue mayusculas de minusculas.
     *
     * @example t_tipo_instruccion tipo = parsear_instruccion("JNZ");  // INSTR_JNZ
 */
t_tipo_instruccion parsear_instruccion(const char *instruccion_str);

/**
     * @brief Decode: parte la linea de texto en tipo de instruccion y parametros.
     *        Separa por espacios. El primer token es el tipo; los siguientes son
     *        los parametros (maximo 4). No modifica `linea`: copia cada parametro.
     *
     * @param linea_instruccion: instruccion completa tal como la devolvio fetch
     * @return t_instruccion*: estructura reservada con malloc, o NULL si `linea`
     *         es NULL. Si la instruccion no se reconoce, el tipo es INSTR_DESCONOCIDA.
     *         Liberar con destruir_instruccion().
     *
     * @note No limpia saltos de linea: "EXIT\n" no se reconoceria como EXIT.
     *
     * @example t_instruccion *instr = decode("SET AX 6");
     *          // instr->tipo == INSTR_SET, instr->parametros == {"AX", "6"}
 */
t_instruccion *decode(char *linea_instruccion);

/**
     * @brief Libera una instruccion creada por decode, con sus parametros.
     *
     * @param instr: instruccion a liberar (si es NULL no hace nada)
     *
     * @example destruir_instruccion(instr);
 */
void destruir_instruccion(t_instruccion *instr);

/**
     * @brief Busca un registro por nombre y devuelve un puntero a ese campo, para
     *        poder leerlo o escribirlo directamente.
     *
     * @param registros:  contexto de ejecucion del Job (los 14 registros)
     * @param nombre_reg: "PC", "P0".."P5", "AX", "BX", "CX", "DX", "E1", "E2" o "E3"
     * @return uint32_t*: direccion del campo dentro de `registros`, o NULL si el
     *         nombre no corresponde a ningun registro (ej: "6"). Hay que revisar
     *         el NULL antes de usar el puntero.
     *
     * @example uint32_t *ax = obtener_registro(&registros, "AX");
     *          *ax = 10;   // ahora registros.AX vale 10
 */
uint32_t *obtener_registro (t_registros_core *registros, const char *nombre_reg);

/**
     * @brief Devuelve el valor numerico de un parametro, sea un registro o un numero.
     *
     * @param registros: contexto de ejecucion del Job
     * @param parametro: nombre de registro (ej: "BX") o numero en texto (ej: "256")
     * @return uint32_t: el contenido del registro, o el numero convertido con atoi
     *
     * @example uint32_t v = leer_valor(&registros, "BX");   // el contenido de BX
     *          uint32_t w = leer_valor(&registros, "256");  // 256
 */
uint32_t leer_valor(t_registros_core *registros, const char *parametro);

/**
     * @brief Execute: ejecuta la instruccion ya decodificada, modificando los
     *        registros. Hoy implementa NOOP, SET, SUM, SUB y JNZ; el resto de las
     *        instrucciones no hace nada y devuelve EXEC_OK.
     *
     * @param instr:     instruccion decodificada (salida de decode)
     * @param registros: contexto del Job; se modifica
     * @param jid:       Job que ejecuta
     * @param logger:    logger del Core
     * @return t_resultado_execute: EXEC_OK (el llamador debe sumar 1 al PC),
     *         EXEC_PC_MODIFICADO (la instruccion toco el PC: NO sumar 1) o
     *         EXEC_ERROR (reservado, todavia no se devuelve).
     *
     * @example t_resultado_execute res = execute(instr, &registros, jid, logger);
     *          if (res == EXEC_OK) registros.PC++;
 */
t_resultado_execute execute(t_instruccion *instr, t_registros_core *registros, uint32_t jid, t_log *logger);

#endif // CPU_INSTRUCCIONES_H