#ifndef CORES_H_
#define CORES_H_

void atender_core(int socket_cliente, t_log* logger);
void registrar_core_libre(t_core* core);
void manejar_desconexion_core(t_core* core, t_log* logger);
void manejar_job_desalojado(t_core* core, t_buffer* buffer);
void enviar_job_a_core(int socket_core, t_jcb* job);
void enviar_interrupcion(uint32_t jid, uint32_t rafaga);

#endif // CORES_H_