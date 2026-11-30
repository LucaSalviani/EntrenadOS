#ifndef CONEXIONES_H_
#define CONEXIONES_H_
 
#include <errno.h>
#include <netdb.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <sys/socket.h>
 
/**
 * @brief Inicia un servidor en la ip y puerto correspondientes
 * 
 * @param ip: ip del servidor que estamos creando
 * @param puerto: puerto del servidor que estamos creando
 * @return int: ID del file descriptor del socket del servidor
 * 
 * @example int socketServidor = iniciar_servidor("192.168.0.1", 2340);
 */
int iniciar_servidor(char *ip, char *puerto);
 
/**
 * @brief Acepta una nueva conexion entrante (bloqueante).
 *
 * @param socket_servidor: FD del socket servidor
 * @return int: FD del nuevo socket cliente, -1 si fallo
 *
 * @example int cliente = esperar_cliente(socketServidor);
 */
int esperar_cliente(int socket_servidor);
 
/**
 * @brief Inicia un cliente conectandose a un servidor en la ip y puerto correspondientes
 * 
 * @param ip: ip del servidor al que nos conectamos
 * @param puerto: puerto del servidor al cual nos conectamos
 * @return int: ID del file descriptor del socket creado con el servidor
 * 
 * @example int socketCliente = conectar_a_servidor("192.168.0.1", 2340);
 */
int conectar_a_servidor(char *ip, char *puerto);
 
/**
 * @brief Cierra un socket liberando el FD.
 */
void liberar_conexion(int socket);
 
#endif // CONEXIONES_H_