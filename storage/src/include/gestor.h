#ifndef GESTOR_H_
#define GESTOR_H_

#include "../../../utils/src/utils/utils.h"
#include <commons/collections/list.h>
#include <commons/string.h>
#include <fcntl.h>
#include <pthread.h>
#include <readline/history.h>
#include <readline/readline.h>
#include <signal.h>
#include <stdbool.h>
#include <stdint.h>
#include <string.h>
#include <strings.h>
#include <sys/mman.h>
#include <sys/stat.h>
#include <time.h>
#include <unistd.h>

#include "storage_config.h"
#include "storage.h"
#include "volumen.h"
#include "fat.h"
#include "directorio.h"
#include "checkpoints.h"
#include "consola.h"
#include "conexiones.h"
#include "journal.h"

#endif // GESTOR_H_