#ifndef SYSCALLS_H_
#define SYSCALLS_H_

void manejar_init_job(t_core* core, t_buffer* buffer, t_log* logger);
void manejar_exit(t_core* core, t_buffer* buffer, t_log* logger);
void manejar_alloc(t_core* core, t_buffer* buffer, t_log* logger);
void manejar_free(t_core* core, t_buffer* buffer, t_log* logger);
void manejar_page_fault(t_core* core, t_buffer* buffer, t_log* logger);
void manejar_load_batch(t_core* core, t_buffer* buffer, t_log* logger);
void manejar_label(t_core* core, t_buffer* buffer, t_log* logger);
void manejar_report(t_core* core, t_buffer* buffer, t_log* logger);
void manejar_save_checkpoint(t_core* core, t_buffer* buffer, t_log* logger);
void manejar_load_checkpoint(t_core* core, t_buffer* buffer, t_log* logger);
void manejar_delete_checkpoint(t_core* core, t_buffer* buffer, t_log* logger);

#endif // SYSCALLS_H_