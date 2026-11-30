#ifndef PLANIFICACION_H_
#define PLANIFICACION_H_

void iniciar_planificador(void);
t_jcb* init_job(char* path);
void planificador_largo_plazo(void);
void asignar_corto_plazo(void);
void finalizar_job(t_jcb* job, char* motivo);
void encolar_ready(t_jcb* job);
void bloquear_job(t_core* core, t_jcb* job);
void desbloquear_job(t_jcb* job);

#endif // PLANIFICACION_H_