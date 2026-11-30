#include "conexiones.h"

int iniciar_servidor(char *ip, char *puerto)
{
    int optVal = 1;
    struct addrinfo hints, *serverInfo;


    // Configurar tipo de conexion
    memset(&hints, 0, sizeof(hints));
    hints.ai_family   = AF_INET;
    hints.ai_socktype = SOCK_STREAM;
    hints.ai_flags    = AI_PASSIVE;

    // Cargo la informacion en serverInfo y chequeo que se haya hecho correctamente
    int rv = getaddrinfo(ip, puerto, &hints, &serverInfo);
    if (rv != 0) {
        fprintf(stderr, "[iniciar_servidor] getaddrinfo: %s\n", gai_strerror(rv));
        return -1;
    }

    // Creo el socket del servidor y chequeo que se haya hecho correctamente
    int socket_servidor = socket(serverInfo->ai_family,
                                 serverInfo->ai_socktype,
                                 serverInfo->ai_protocol);
    if (socket_servidor == -1) {
        fprintf(stderr, "[iniciar_servidor] socket: %s\n", strerror(errno));
        freeaddrinfo(serverInfo);
        return -1;
    }
    
    // Permito reutilizar el puerto inmediatamente si el modulo se reinicia
    int sockOpt = setsockopt(socket_servidor, SOL_SOCKET, SO_REUSEADDR, &optVal, sizeof(optVal));
    if (sockOpt == -1) {
        fprintf(stderr, "[iniciar_servidor] setsockopt: %s\n", strerror(errno));
        freeaddrinfo(serverInfo);
        return -1;
    }
   
    // Asigno la ip y el puerto al socket para que el SO sepa donde escuchar
    int bindVal = bind(socket_servidor, serverInfo->ai_addr, serverInfo->ai_addrlen);
    if (bindVal == -1) {
        fprintf(stderr, "[iniciar_servidor] bind: %s\n", strerror(errno));
        freeaddrinfo(serverInfo);
        return -1;
    }

    // Pongo el socket a escuchar conexiones entrantes
    int listenVal = listen(socket_servidor, SOMAXCONN);
    if (listenVal == -1) {
        fprintf(stderr, "[iniciar_servidor] listen: %s\n", strerror(errno));
        freeaddrinfo(serverInfo);
        return -1;
    }

    freeaddrinfo(serverInfo);
    return socket_servidor;
}

int esperar_cliente(int socket_servidor)
{
    // Bloquea hasta que un cliente se conecte y devuelve su FD
    int cliente = accept(socket_servidor, NULL, NULL);
    if (cliente == -1)
        fprintf(stderr, "[esperar_cliente] accept: %s\n", strerror(errno));
    return cliente;
}

int conectar_a_servidor(char *ip, char *puerto)
{
    struct addrinfo hints, *serverInfo, *p;

    // Configurar tipo de conexion
    memset(&hints, 0, sizeof(hints));
    hints.ai_family   = AF_INET;
    hints.ai_socktype = SOCK_STREAM;

    // Resuelvo la ip y puerto del servidor destino
    int rv = getaddrinfo(ip, puerto, &hints, &serverInfo);
    if (rv != 0) {
        fprintf(stderr, "[conectar_a_servidor] getaddrinfo: %s\n", gai_strerror(rv));
        return -1;
    }

    // Intento conectarme al servidor probando todas las direcciones resueltas por getaddrinfo
    int socket_cliente = -1;
    for (p = serverInfo; p != NULL; p = p->ai_next) {
        // Creo el socket para esta interfaz
        socket_cliente = socket(p->ai_family, p->ai_socktype, p->ai_protocol);
        if (socket_cliente == -1) continue; // si fallo, pruebo la siguiente

        // Intento conectarme al servidor
        if (connect(socket_cliente, p->ai_addr, p->ai_addrlen) != -1) break; // si funciono, salgo del loop

        // Si no pude conectarme, cierro el socket y pruebo la siguiente interfaz
        close(socket_cliente);
        socket_cliente = -1;
    }

    freeaddrinfo(serverInfo);

    // Si socket_cliente es -1, ninguna conexion funciono
    if (socket_cliente == -1)
        fprintf(stderr, "[conectar_a_servidor] no se pudo conectar a %s:%s - %s\n",
                ip, puerto, strerror(errno));
    return socket_cliente;
}

void liberar_conexion(int socket)
{
    close(socket);
}