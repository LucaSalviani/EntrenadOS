#ifndef JCB_H_
#define JCB_H_

t_jcb* jcb_create(uint32_t jid, char* path);
void jcb_destroy(t_jcb* job);
uint32_t siguiente_jid(void);
void cambiar_estado(t_jcb* job, t_estado_job nuevo_estado);
char* nombre_estado(t_estado_job estado);
unsigned long ahora_ms(void);

#endif // JCB_H_