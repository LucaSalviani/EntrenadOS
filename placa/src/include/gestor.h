#ifndef GESTOR_H
#define GESTOR_H

#include "../../../utils/src/utils/utils.h"
#include <commons/collections/list.h>
#include <commons/collections/dictionary.h>  // jid -> estructuras del Job
#include <pthread.h>
#include <semaphore.h>
#include <stdbool.h>
#include <stdint.h>
#include <string.h>
#include <unistd.h>                           // usleep para RETARDO_MEMORIA / RETARDO_OFFLOAD

#include <commons/bitarray.h>   // bitmap de slots del Offload
#include <commons/string.h>     // string_itoa para las claves del diccionario
#include <signal.h>             // SIGPIPE
#include <unistd.h>             // ftruncate, usleep

#include "placa_config.h"
#include "placa.h"
#include "placa_conexiones.h"
#include "memoria.h"
#include "offload.h"
#include "paginacion.h"
#include "instrucciones.h"
#include "job.h"
#include "reemplazo.h"
#include "placa_consola.h"

#endif // GESTOR_H