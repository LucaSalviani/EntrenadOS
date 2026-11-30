#include "./include/gestor.h"

// Lee el archivo y devuelve una lista con una instrucción (char*) por línea.
// La posición en la lista es el número de instrucción: el PC la usa directo.
t_list* instrucciones_cargar(char* nombre_archivo) {
    char* path = (nombre_archivo[0] == '/')
        ? strdup(nombre_archivo)
        : string_from_format("%s/%s", placa_config.path_instrucciones, nombre_archivo);
    FILE* archivo = fopen(path, "r");
    free(path);
    if (archivo == NULL) return NULL;

    t_list* instrucciones = list_create();
    char* linea = NULL;
    size_t tam = 0;
    while (getline(&linea, &tam, archivo) != -1) {   // getline reserva/agranda "linea" sola
        char* instruccion = strdup(linea);           // copia: el trim hace realloc y no hay que tocar "linea"
        string_trim_right(&instruccion);             // saca el '\n' (y '\r' si viene de Windows)
        list_add(instrucciones, instruccion);
    }
    log_info(logger, "Cargadas %d instrucciones para %s", list_size(instrucciones), nombre_archivo);
    free(linea);
    fclose(archivo);
    return instrucciones;
}

// NULL si el PC se pasa del final del archivo
char* instrucciones_obtener(t_list* instrucciones, uint32_t pc) {
    if (pc >= list_size(instrucciones)) return log_error(logger, "PC %u fuera de rango (max %u)", pc, list_size(instrucciones)), NULL;
    return list_get(instrucciones, pc);
}

void instrucciones_destruir(t_list* instrucciones) {
    list_destroy_and_destroy_elements(instrucciones, free);
}
