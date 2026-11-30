#ifndef JOB_H
#define JOB_H

extern t_dictionary* jobs;   // Es extern para usarlo en la consola

void jobs_init();
void clave_de(uint32_t jid, char clave[12]);
bool jobs_crear(uint32_t jid, char* nombre_archivo);
t_job_placa* jobs_buscar(uint32_t jid);
char* jobs_obtener_instruccion(uint32_t jid, uint32_t pc);
void jobs_finalizar(uint32_t jid);


#endif // JOB_H