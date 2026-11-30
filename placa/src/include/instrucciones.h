#ifndef INSTRUCCIONES_H
#define INSTRUCCIONES_H

t_list* instrucciones_cargar(char* nombre_archivo);
char* instrucciones_obtener(t_list* instrucciones, uint32_t pc);
void instrucciones_destruir(t_list* instrucciones);

#endif // INSTRUCCIONES_H