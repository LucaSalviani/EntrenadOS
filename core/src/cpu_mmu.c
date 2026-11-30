#include "cpu_mmu.h"

// Le pide a la Placa el marco de una pagina del Job.
static t_resultado_mmu pedir_marco(int socket_placa, uint32_t jid, uint32_t nro_pagina, uint32_t *marco) {
    t_buffer *pedido = buffer_create();
    buffer_pack(pedido, &jid, sizeof(uint32_t));
    buffer_pack(pedido, &nro_pagina, sizeof(uint32_t));
    stream_send(socket_placa, OP_OBTENER_MARCO, pedido);
    buffer_destroy(pedido);

    int op = stream_recv_header(socket_placa);
    if (op == -1) return MMU_ERROR;

    // La Placa responde: OP_RESPUESTA_MARCO [marco] | OP_PAGE_FAULT (vacio) | OP_PLACA_ERROR (vacio)
    if (op == OP_RESPUESTA_MARCO) {
        t_buffer *respuesta = buffer_create();
        stream_recv_buffer(socket_placa, respuesta);
        buffer_unpack(respuesta, marco, sizeof(uint32_t));
        buffer_destroy(respuesta);
        return MMU_OK;
    }
    stream_recv_empty(socket_placa);
    if (op == OP_PAGE_FAULT) return MMU_PAGE_FAULT;
    return MMU_ERROR;   // OP_PLACA_ERROR: pagina inexistente / liberada
}

t_resultado_mmu mmu_traducir(int socket_placa, uint32_t jid, uint32_t dir_logica, uint32_t tamanio,
                             uint32_t tam_pagina, t_list *tramos, bool *paginas_lockeadas,
                             uint32_t *pagina_fault, t_log *logger) {
    if (tam_pagina == 0) return MMU_ERROR;

    uint32_t dir = dir_logica;
    uint32_t restante = tamanio;

    // Un acceso puede abarcar varias paginas: lo recorto pagina por pagina
    while (restante > 0) {
        uint32_t nro_pagina = dir / tam_pagina;
        uint32_t desplazamiento = dir % tam_pagina;
        uint32_t bytes = tam_pagina - desplazamiento;   // lo que queda de esta pagina
        if (bytes > restante) bytes = restante;

        uint32_t marco;
        t_resultado_mmu resultado = pedir_marco(socket_placa, jid, nro_pagina, &marco);
        if (resultado == MMU_PAGE_FAULT) {
            log_info(logger, "## JID: %u - Page Fault - Página: %u", jid, nro_pagina);
            *pagina_fault = nro_pagina;
            return MMU_PAGE_FAULT;
        }
        if (resultado == MMU_ERROR) return MMU_ERROR;

        *paginas_lockeadas = true;   // la Placa dejo lockeada esta pagina

        t_tramo *tramo = malloc(sizeof(t_tramo));
        tramo->dir_fisica = marco * tam_pagina + desplazamiento;
        tramo->tamanio = bytes;
        list_add(tramos, tramo);

        dir += bytes;
        restante -= bytes;
    }
    return MMU_OK;
}

void deslockear_paginas(int socket_placa, uint32_t jid, t_log *logger) {
    t_buffer *pedido = buffer_create();
    buffer_pack(pedido, &jid, sizeof(uint32_t));
    stream_send(socket_placa, OP_DESLOCKEAR_PAGINAS, pedido);
    buffer_destroy(pedido);

    int op = stream_recv_header(socket_placa);
    if (op != -1) stream_recv_empty(socket_placa);
    if (op != OP_PLACA_OK)
        log_error(logger, "## JID: %u - La Placa no pudo deslockear las paginas", jid);
}

bool mmu_leer(int socket_placa, uint32_t jid, t_list *tramos, void *destino, t_log *logger) {
    uint32_t offset = 0;
    for (int i = 0; i < list_size(tramos); i++) {
        t_tramo *t = list_get(tramos, i);
        t_buffer *pedido = buffer_create();
        buffer_pack(pedido, &jid, sizeof(uint32_t));
        buffer_pack(pedido, &t->dir_fisica, sizeof(uint32_t));
        buffer_pack(pedido, &t->tamanio, sizeof(uint32_t));
        stream_send(socket_placa, OP_LEER_MEMORIA, pedido);
        buffer_destroy(pedido);

        int op = stream_recv_header(socket_placa);
        if (op == -1) return false;
        t_buffer *resp = buffer_create();
        stream_recv_buffer(socket_placa, resp);
        if (op != OP_RESPUESTA_MEMORIA) { buffer_destroy(resp); return false; }
        buffer_unpack(resp, (char *)destino + offset, t->tamanio);
        buffer_destroy(resp);

        log_info(logger, "## JID: %u - Acción: Lectura - Dirección Física: %u - Tamaño: %u", jid, t->dir_fisica, t->tamanio);
        offset += t->tamanio;
    }
    return true;
}

bool mmu_escribir(int socket_placa, uint32_t jid, t_list *tramos, const void *origen, t_log *logger) {
    uint32_t offset = 0;
    for (int i = 0; i < list_size(tramos); i++) {
        t_tramo *t = list_get(tramos, i);
        t_buffer *pedido = buffer_create();
        buffer_pack(pedido, &jid, sizeof(uint32_t));
        buffer_pack(pedido, &t->dir_fisica, sizeof(uint32_t));
        buffer_pack(pedido, &t->tamanio, sizeof(uint32_t));
        buffer_pack(pedido, (char *)origen + offset, t->tamanio);
        stream_send(socket_placa, OP_ESCRIBIR_MEMORIA, pedido);
        buffer_destroy(pedido);

        int op = stream_recv_header(socket_placa);
        if (op == -1) return false;
        stream_recv_empty(socket_placa);
        // La Placa responde OP_RESPUESTA_MEMORIA vacio (el Planificador espera OP_PLACA_OK: ver nota al grupo)
        if (op != OP_RESPUESTA_MEMORIA && op != OP_PLACA_OK) return false;

        log_info(logger, "## JID: %u - Acción: Escritura - Dirección Física: %u - Tamaño: %u", jid, t->dir_fisica, t->tamanio);
        offset += t->tamanio;
    }
    return true;
}

static void destruir_tramos(t_list *tramos) { list_destroy_and_destroy_elements(tramos, free); }

t_resultado_execute ejecutar_entrenamiento(t_instruccion *instr, t_registros_core *registros, uint32_t jid,
                                           int socket_placa, uint32_t tam_pagina, uint32_t *pagina_fault, t_log *logger) {
    bool es_update = (instr->tipo == INSTR_UPDATE);
    if (instr->cant_parametros != (es_update ? 3 : 4)) return EXEC_ERROR;

    uint32_t *dir[3];
    for (int i = 0; i < 3; i++) {
        dir[i] = obtener_registro(registros, instr->parametros[i]);
        if (dir[i] == NULL) return EXEC_ERROR;
    }
    uint32_t *acc = NULL;
    if (!es_update) {
        acc = obtener_registro(registros, instr->parametros[3]);
        if (acc == NULL) return EXEC_ERROR;
    }

    // 1) Traduzco las 3 direcciones ANTES de tocar memoria o registros
    t_list *tramos[3];
    bool lock = false;
    t_resultado_mmu r = MMU_OK;
    int creados = 0;
    for (int i = 0; i < 3 && r == MMU_OK; i++) {
        tramos[i] = list_create();
        creados++;
        r = mmu_traducir(socket_placa, jid, *dir[i], sizeof(uint32_t), tam_pagina, tramos[i], &lock, pagina_fault, logger);
    }
    if (r != MMU_OK) {
        for (int i = 0; i < creados; i++) destruir_tramos(tramos[i]);
        deslockear_paginas(socket_placa, jid, logger);
        return (r == MMU_PAGE_FAULT) ? EXEC_PAGE_FAULT : EXEC_ERROR;
    }

    // 2) Leo solo los E que la instruccion consume
    uint32_t e1, e2, e3 = registros->E3;
    bool ok = mmu_leer(socket_placa, jid, tramos[0], &e1, logger) &&
              mmu_leer(socket_placa, jid, tramos[1], &e2, logger);
    if (ok && es_update) ok = mmu_leer(socket_placa, jid, tramos[2], &e3, logger);

    // 3) Calculo y escribo solo los E modificados
    if (ok) {
        if (es_update) {
            e2 = (e2 + e1) / 2;
            e3 = e3 - e2;
            ok = mmu_escribir(socket_placa, jid, tramos[1], &e2, logger) &&
                 mmu_escribir(socket_placa, jid, tramos[2], &e3, logger);
        } else {
            if (instr->tipo == INSTR_FORWARD) *acc = *acc + e1 * e2;
            else                              *acc = *acc - e1 * e2;
            e3 = *acc;
            ok = mmu_escribir(socket_placa, jid, tramos[2], &e3, logger);
        }
    }
    if (ok) { registros->E1 = e1; registros->E2 = e2; registros->E3 = e3; }

    for (int i = 0; i < 3; i++) destruir_tramos(tramos[i]);
    deslockear_paginas(socket_placa, jid, logger);
    return ok ? EXEC_OK : EXEC_ERROR;
}

t_resultado_execute ejecutar_syscall_memoria(t_instruccion *instr, t_registros_core *registros, uint32_t jid,
                                             int socket_planificador, int socket_placa, uint32_t tam_pagina,
                                             uint32_t *pagina_fault, t_log *logger) {
    // LOAD_BATCH y los tres CHECKPOINT traen un nombre como primer parametro.
    // DELETE_CHECKPOINT solo trae el nombre: no toca memoria.
    bool lleva_nombre = (instr->tipo == INSTR_LOAD_BATCH || instr->tipo == INSTR_SAVE_CHECKPOINT ||
                         instr->tipo == INSTR_LOAD_CHECKPOINT || instr->tipo == INSTR_DELETE_CHECKPOINT);
    bool sin_memoria = (instr->tipo == INSTR_DELETE_CHECKPOINT);
    int base = lleva_nombre ? 1 : 0;
    int esperados = sin_memoria ? 1 : base + 2;
    if (instr->cant_parametros != esperados) return EXEC_ERROR;

    uint32_t dir_logica = 0;
    uint32_t tamanio = 0;
    t_list *tramos = list_create();
    if (!sin_memoria) {
        dir_logica = leer_valor(registros, instr->parametros[base]);
        tamanio = leer_valor(registros, instr->parametros[base + 1]);

        bool lock = false;
        t_resultado_mmu r = mmu_traducir(socket_placa, jid, dir_logica, tamanio, tam_pagina, tramos, &lock, pagina_fault, logger);
        if (r != MMU_OK) {
            destruir_tramos(tramos);
            deslockear_paginas(socket_placa, jid, logger);
            return (r == MMU_PAGE_FAULT) ? EXEC_PAGE_FAULT : EXEC_ERROR;
        }
    }

    // El Job se bloquea: cuando vuelva tiene que seguir con la instruccion siguiente
    t_registros_core contexto = *registros;
    contexto.PC++;

    t_buffer *buffer = buffer_create();
    buffer_pack(buffer, &jid, sizeof(uint32_t));
    buffer_pack(buffer, &contexto, sizeof(t_registros_core));
    if (lleva_nombre) buffer_pack_string(buffer, instr->parametros[0]);
    buffer_pack(buffer, &tamanio, sizeof(uint32_t));
    uint32_t cantidad = list_size(tramos);
    buffer_pack(buffer, &cantidad, sizeof(uint32_t));
    for (uint32_t i = 0; i < cantidad; i++) {
        t_tramo *t = list_get(tramos, i);
        buffer_pack(buffer, &t->dir_fisica, sizeof(uint32_t));
        buffer_pack(buffer, &t->tamanio, sizeof(uint32_t));
    }

    int opcode;
    switch (instr->tipo) {
        case INSTR_LOAD_BATCH:        opcode = OP_SYS_LOAD_BATCH; break;
        case INSTR_LABEL:             opcode = OP_SYS_LABEL; break;
        case INSTR_SAVE_CHECKPOINT:   opcode = OP_SYS_SAVE_CHECKPOINT; break;
        case INSTR_LOAD_CHECKPOINT:   opcode = OP_SYS_LOAD_CHECKPOINT; break;
        case INSTR_DELETE_CHECKPOINT: opcode = OP_SYS_DELETE_CHECKPOINT; break;
        default:                      opcode = OP_SYS_REPORT; break;
    }
    stream_send(socket_planificador, opcode, buffer);
    buffer_destroy(buffer);
    destruir_tramos(tramos);
    return EXEC_BLOQUEADO;
}