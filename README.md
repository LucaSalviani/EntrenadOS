# EntrenadOS

Simulador de un sistema operativo distribuido, desarrollado en equipo para la materia **Sistemas Operativos** (UTN FRBA, 2.º cuatrimestre 2026). Está escrito en **C** y corre en varias máquinas virtuales Linux: cada módulo es un proceso independiente y se comunica con los demás por **sockets TCP** usando un protocolo binario propio.

> Integrantes del equipo: _[completar con nombres y usuarios de GitHub]_

## Módulos

| Módulo | Qué hace |
| --- | --- |
| **Core** | Simula la CPU. Ejecuta el ciclo de instrucción (fetch, decode y execute) y traduce direcciones lógicas a físicas con una MMU paginada. Maneja page faults, syscalls e interrupciones con el Planificador. |
| **Planificador** | Planifica los procesos (Jobs) y atiende las syscalls. Soporta FIFO, Round Robin y HRRN, con grado de multiprogramación configurable. |
| **Placa** | Memoria principal paginada. Reemplazo de páginas con CLOCK-M o LRU y área de offload en archivo (swap). |
| **Storage** | Sistema de archivos simulado con bloques, tabla FAT, directorio, journal y checkpoints. |
| **utils** | Biblioteca compartida: conexiones, serialización de buffers y streams, logging y configuración. |

```
Core <----> Planificador <----> Storage
  ^               ^
  |               |
  +-----> Placa <-+
```

## Mi parte: módulo Core

Implementé el módulo Core (`core/`, ~1.200 líneas de C):

- **Ciclo de instrucción:** parseo y decodificación de instrucciones (`cpu_instrucciones.c`) y ejecución sobre un conjunto de registros.
- **MMU** (`cpu_mmu.c`): divide cada acceso en tramos por página, pide el marco a la Placa y devuelve las direcciones físicas. Si falta una página, devuelve un page fault al Planificador. Las páginas se bloquean mientras se usan y se liberan al terminar la instrucción.
- **Comunicación:** conexión con el Planificador y la Placa, envío de syscalls (init job, alloc, free, exit), desalojo de Jobs e interrupciones.
- **Pruebas de la entrega final:** el script `scripts/prueba.sh` y las configuraciones de `configs/`.

## Compilar y ejecutar

Requiere la biblioteca [so-commons-library](https://github.com/sisoputnfrba/so-commons-library) de la cátedra:

```bash
git clone https://github.com/sisoputnfrba/so-commons-library
cd so-commons-library && make debug && make install
```

Cada módulo se compila por separado con `make` y deja el ejecutable en `bin/`:

```bash
cd core && make
./bin/core <path_config> <identificador>
```

Se abre todo junto en VS Code con `code tp.code-workspace`.

## Pruebas

`configs/` tiene una carpeta por prueba y por corrida (planificación FIFO, HRRN y RR; reemplazo de memoria LRU y CLOCK-M; storage con checkpoints y journal; estabilidad). Cada una trae los `.config` de los cuatro módulos y el Job inicial.

`scripts/prueba.sh` despliega, compila y corre una prueba en cada VM. Cada módulo corre en una ventana de tmux, así se ve en vivo y se le puede escribir. Las IPs se editan en `scripts/maquinas.env`.

```bash
./scripts/prueba.sh desplegar
./scripts/prueba.sh correr planificacion fifo
```
