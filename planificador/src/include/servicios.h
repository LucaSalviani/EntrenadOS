#ifndef SERVICIOS_H_
#define SERVICIOS_H_

void iniciar_servicios(void);
void servicio_loader_encolar(t_jcb* job, char* archivo, uint32_t tamanio, t_list* tramos);
void servicio_labeler_encolar(t_jcb* job, uint32_t tamanio, t_list* tramos);
void servicio_logger_encolar(t_jcb* job, uint32_t tamanio, t_list* tramos);
typedef enum { CHECKPOINT_GUARDAR, CHECKPOINT_CARGAR, CHECKPOINT_ELIMINAR } t_operacion_checkpoint;
void servicio_storage_encolar(t_jcb* job, t_operacion_checkpoint operacion, char* nombre, uint32_t tamanio, t_list* tramos);

#endif // SERVICIOS_H_