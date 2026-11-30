#ifndef ALGORITMOS_H_
#define ALGORITMOS_H_

void parsear_algoritmo(char* nombre);
void iniciar_quantum(t_jcb* job);
t_jcb* seleccionar_siguiente_ready(t_list* cola_ready);

#endif // ALGORITMOS_H_