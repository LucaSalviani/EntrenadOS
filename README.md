EntrenadOS

Simulador de un cluster de entrenamiento de inteligencia artificial, construido como un sistema operativo distribuido en C. Es el trabajo práctico cuatrimestral de Sistemas Operativos (UTN FRBA, 2.º cuatrimestre 2026), desarrollado en equipo.

Los usuarios envían Jobs de entrenamiento, que esperan en una cola hasta que el cluster tiene recursos. El sistema los planifica, ejecuta sus instrucciones, les administra la memoria y guarda el estado de los modelos en disco para retomarlos, incluso después de una caída.

Qué simula

Un Job de entrenamiento repite el mismo ciclo muchas veces, igual que el entrenamiento de una red neuronal:

Carga un lote de datos (LOAD_BATCH).
Pasada hacia adelante (FORWARD): procesa el lote a través de las capas del modelo.
Pasada hacia atrás (BACKWARD): recorre las capas en sentido inverso y calcula las correcciones (gradientes).
Actualización (UPDATE): aplica las correcciones sobre los pesos del modelo.
Guarda un checkpoint (SAVE_CHECKPOINT) para poder retomar el entrenamiento más tarde.

En el simulador, estas operaciones se representan con aritmética simple sobre enteros de 4 bytes. Lo que importa es el sistema operativo que las sostiene. Dos condiciones del entorno marcan el diseño:

El espacio de trabajo de un Job es más grande que la memoria disponible, y varios Jobs conviven a la vez. Hace falta memoria virtual con paginación y reemplazo de páginas.
Un entrenamiento puede durar días. Hace falta persistir el estado de forma segura, con un sistema de archivos que se recupere solo ante una caída.

Un Job es un archivo de pseudocódigo. Este es un paso de entrenamiento típico, simplificado:

ALLOC P0 4096                 # reserva espacio de trabajo en la memoria
LOAD_BATCH lote1 P1 CX        # trae un lote de datos
FORWARD P0 P1 P2 BX           # pasada hacia adelante
BACKWARD P0 P1 P2 BX          # pasada hacia atrás
UPDATE P2 P3 P0               # actualiza los pesos
SAVE_CHECKPOINT modelo7 P0 BX # guarda el modelo
EXIT
Arquitectura

Cada módulo es un proceso independiente, escrito en C, que puede correr en una máquina distinta. Se comunican por sockets TCP con un protocolo binario propio.

Core <----> Planificador <----> Storage
  ^               ^
  |               |
  +-----> Placa <-+
Módulo	Rol	Conceptos de SO
Planificador	Administra la cola de Jobs y atiende las syscalls. Incluye tres servicios: Loader (carga de datos), Labeler (entrada por teclado) y Logger (reportes).	Modelo de 5 estados, planificación de largo y corto plazo (FIFO, Round Robin, HRRN), multiprogramación, servidor multihilo
Core	Simula la CPU. Ejecuta los Jobs instrucción por instrucción. Puede haber varios Cores conectados al mismo tiempo.	Ciclo de instrucción (fetch, decode, execute y check interrupt), registros, MMU, page faults, interrupciones
Placa	Memoria del sistema (como la de una GPU). Guarda las instrucciones y el espacio de trabajo de los Jobs.	Paginación bajo demanda, tablas de páginas por Job, reemplazo LRU o Clock Modificado, page locking, área de swap (Offload)
Storage	Guarda los checkpoints de los modelos, que sobreviven al Job que los creó.	Sistema de archivos FAT32 propio, journaling con recuperación ante fallas, operaciones idempotentes
utils	Biblioteca compartida.	Conexiones, serialización de buffers, logging y configuración
Planificación

El Planificador mantiene los Jobs en cinco estados (NEW, READY, EXEC, BLOCKED y EXIT). Un Job pasa de NEW a READY por FIFO mientras el grado de multiprogramación lo permita. El algoritmo de corto plazo (FIFO, Round Robin o HRRN) se elige por configuración. Para HRRN se estima cada ráfaga con un factor alfa configurable. Al terminar, cada Job deja estadísticas: tiempos de espera, page faults, syscalls y memoria máxima usada.

Memoria

La Placa usa paginación bajo demanda: un Job arranca sin marcos y cada página se carga recién cuando la accede. Si la página no está en memoria, el Core devuelve el Job al Planificador con un page fault y la Placa la trae desde el Offload. Cuando no quedan marcos libres, se elige una víctima entre todos los Jobs, salvo las páginas bloqueadas por un acceso en curso (page locking).

Persistencia

El Storage implementa un sistema de archivos tipo FAT con superbloque, tabla FAT, directorio y bloques de datos. Antes de aplicar una operación, la anota en un journal (con una marca de commit y otra de aplicado). Si el módulo se cae en medio de una operación, al reiniciar recorre el journal, descarta lo incompleto y vuelve a aplicar lo que quedó a medias, de modo que el sistema de archivos queda consistente.

Compilar y ejecutar

Requiere la biblioteca so-commons-library de la cátedra:

bash
git clone https://github.com/sisoputnfrba/so-commons-library
cd so-commons-library && make debug && make install

Cada módulo se compila por separado con make y deja el ejecutable en bin/:

bash
cd core && make
./bin/core <path_config> <identificador>

El proyecto se abre completo en VS Code con code tp.code-workspace. Orden de arranque: Storage y Placa primero, después el Planificador y por último los Cores.

Pruebas y despliegue

La carpeta configs/ tiene una configuración por prueba y por corrida:

Prueba	Corridas
planificacion	FIFO, Round Robin, HRRN
memoria	LRU, Clock Modificado
storage	Checkpoints, sistema de archivos lleno
journal	Recuperación ante fallas (a, b)
servicios, estabilidad	Servicios del Planificador y estabilidad del sistema

scripts/prueba.sh despliega, compila y corre cada prueba en las máquinas virtuales según scripts/maquinas.env. Cada módulo corre en una ventana de tmux, así se puede ver en vivo y escribirle por consola.

bash
./scripts/prueba.sh desplegar
./scripts/prueba.sh correr planificacion fifo
Tecnologías

C, sockets TCP, pthreads, Linux, Make, Git y GitHub, tmux y Bash para el despliegue, y so-commons-library.
