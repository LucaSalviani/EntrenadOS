#!/bin/bash
# prueba.sh: despliegue y corrida de las pruebas de EntrenadOS en esta VM.
# Uso:  ./prueba.sh <subcomando> <prueba> <corrida> [id_core]
#   subcomandos: desplegar | compilar | correr | parar | verificar | core | sacar-core
#                matar-storage | cortar | storage | reanudar   (flujo de Journal, no borran el estado)
#                ver | logs     (entrar a los modulos en vivo / seguir los logs de esta VM)
#   ejemplo:     ./prueba.sh desplegar          (una vez por VM; no lleva prueba ni corrida)
#                ./prueba.sh correr planificacion fifo
#                ./prueba.sh ver                (para escribirle al Labeler, INFO en la Placa, LS en el Storage)
#                ./prueba.sh logs planificacion fifo
#                ./prueba.sh sacar-core estabilidad unica 2   (y luego: core ... 2)
# Cada modulo corre en su ventana de tmux (sesion "tp"): se ve en vivo y se le puede escribir.
#   Adentro de tmux: Ctrl+b w elegir modulo | Ctrl+b n / p siguiente / anterior | Ctrl+b [ scrollear (q sale)
#                    Ctrl+b d salir SIN cortar nada (los modulos siguen corriendo)
# Se corre en CADA VM: cada una levanta solo los modulos que le tocan segun maquinas.env.
# Los .config NO se generan: se copian de $REPO/configs/<prueba>/<corrida>/ (commiteados en el repo).

ENV=${ENV:-$HOME/maquinas.env}
[ -f "$ENV" ] || { echo "Falta $ENV (copia maquinas.env.ejemplo y editalo)"; exit 1; }
source "$ENV"

SUB=${1:-}; PRUEBA=${2:-}; CORRIDA=${3:-}
# IP de esta VM: la primera de hostname -I que aparezca en maquinas.env (una VM puede tener 2 placas de red)
if [ -z "${MI_IP:-}" ]; then
    HOSTS="$STORAGE_HOST $PLACA_HOST $PLANIFICADOR_HOST"
    for c in $CORES; do HOSTS="$HOSTS ${c#*@}"; done
    for ip in $(hostname -I); do
        case " $HOSTS " in *" $ip "*) MI_IP=$ip; break ;; esac
    done
    MI_IP=${MI_IP:-$(hostname -I | awk '{print $1}')}
fi
SODEPLOY=${SODEPLOY:-$HOME/so-deploy}
SESION=${SESION:-tp}   # sesion de tmux con los modulos de esta VM
CONFIGS=${CONFIGS:-$REPO/configs}
RUN=$BASE/$PRUEBA/$CORRIDA

# ---------- configs: salen del repo (REPO/configs/<prueba>/<corrida>/), no se generan ----------
# Cada carpeta tiene placa.config, planificador.config, storage.config, core.config y job.txt
# (job.txt: una linea con el nombre del Job inicial, ej. PLANIFICACION.asm).
usar_configs() {
    CFG=$CONFIGS/$PRUEBA/$CORRIDA
    [ -d "$CFG" ] || { echo "No existe la carpeta de configs: $CFG"; exit 1; }
    mkdir -p "$RUN/storage"
    for m in placa planificador storage core; do
        [ -f "$CFG/$m.config" ] || { echo "Falta $CFG/$m.config"; exit 1; }
        cp "$CFG/$m.config" "$RUN/"
    done
    [ -f "$CFG/job.txt" ] || { echo "Falta $CFG/job.txt"; exit 1; }
    JOB=$(tr -d '\r\n ' < "$CFG/job.txt")
    # Solo se pisan IPs y rutas (lo que cambia por maquina/corrida); el resto queda como en el repo
    for f in "$RUN"/*.config; do
        sed -i -e "s|^IP_PLACA=.*|IP_PLACA=$PLACA_HOST|" \
               -e "s|^IP_STORAGE=.*|IP_STORAGE=$STORAGE_HOST|" \
               -e "s|^IP_PLANIFICADOR=.*|IP_PLANIFICADOR=$PLANIFICADOR_HOST|" \
               -e "s|^PATH_INSTRUCCIONES=.*|PATH_INSTRUCCIONES=$PRUEBAS/scripts/|" \
               -e "s|^PATH_DATOS=.*|PATH_DATOS=$PRUEBAS/datos/|" \
               -e "s|^PATH_OFFLOAD=.*|PATH_OFFLOAD=./offload.dat|" \
               -e "s|^PATH_STORAGE=.*|PATH_STORAGE=./storage/|" \
               -e "s|^PATH_REPORTES=.*|PATH_REPORTES=./reportes.log|" "$f"
    done
    # Los puertos se leen de los configs: una sola fuente de verdad
    PUERTO_PLACA=$(leer placa.config PUERTO_ESCUCHA)
    PUERTO_PLANIFICADOR=$(leer planificador.config PUERTO_ESCUCHA)
    PUERTO_STORAGE=$(leer storage.config PUERTO_ESCUCHA)
}

leer() { grep "^$2=" "$RUN/$1" | head -1 | cut -d= -f2 | tr -d '\r '; }

# ---------- utilidades ----------
esperar() {   # esperar <ip> <puerto> <nombre>: espera a que el modulo escuche
    local t=0
    until (echo > "/dev/tcp/$1/$2") 2>/dev/null; do
        sleep 1; t=$((t + 1))
        [ "$t" -ge "${TIMEOUT_ESPERA:-120}" ] && { echo "Timeout esperando a $3 en $1:$2"; return 1; }
    done
    echo "$3 listo en $1:$2"
}

lanzar() {    # lanzar <nombre> <comando>: corre el modulo en su propia ventana de tmux; la salida tambien va a <nombre>.out
    # FRENTE="<nombre> [<nombre>...]": esos modulos NO se lanzan; se corren a mano en otra ventana de PuTTY
    case " ${FRENTE:-} " in
        *" $1 "*) echo "$1: corrélo vos en otra ventana de PuTTY ->  cd $RUN && $2"; return ;;
    esac
    [ "${RESUME:-}" = 1 ] || : > "$RUN/$1.out"      # reanudar: las salidas se agregan, no se pisan
    if ! command -v tmux >/dev/null; then           # sin tmux: en segundo plano y sin teclado, como antes
        ( cd "$RUN" && nohup bash -c "$2" >> "$RUN/$1.out" 2>&1 < /dev/null & )
        echo "Lanzado $1 SIN tmux: no se le puede escribir (instalalo con: sudo apt install tmux)"
        return
    fi
    # Si quedo una ventana vieja con ese nombre (modulo cortado o Core reconectado), se reemplaza
    tmux list-windows -t "$SESION" -F '#{window_id} #{window_name}' 2>/dev/null |
        awk -v n="$1" '$2 == n {print $1}' | while read -r w; do tmux kill-window -t "$w"; done
    # Cuando el modulo termina, la ventana queda abierta con su ultima salida a la vista
    local cmd="$2; echo; echo '--- $1 termino ---'; exec bash" ventana
    if tmux has-session -t "$SESION" 2>/dev/null; then
        ventana=$(tmux new-window -d -P -F '#{window_id}' -t "$SESION:" -n "$1" -c "$RUN" "$cmd")
    else
        ventana=$(tmux new-session -d -P -F '#{window_id}' -s "$SESION" -n "$1" -c "$RUN" "$cmd")
    fi
    tmux pipe-pane -t "$ventana" "cat >> '$RUN/$1.out'"     # copia de todo lo que muestra la ventana
    echo "Lanzado $1  (en vivo: ./prueba.sh ver | salida: tail -f $RUN/$1.out)"
}

parar() {
    for m in storage placa planificador core; do pkill -9 -x "$m" 2>/dev/null; done
    command -v tmux >/dev/null && tmux kill-session -t "$SESION" 2>/dev/null   # cierra las ventanas de la corrida anterior
    sleep 1
    # Cuenta solo procesos vivos (un zombie ya esta muerto)
    if ps -eo stat=,comm= | awk '$1 !~ /^Z/ && $2 ~ /^(storage|placa|planificador|core)$/ {n++} END {exit !n}'; then
        echo "Quedan procesos vivos"; return 1
    fi
    # Guardar la corrida anterior (logs, reportes y offload) en una carpeta con fecha
    if compgen -G "$RUN/*.log" >/dev/null || compgen -G "$RUN/*.out" >/dev/null; then
        d="$RUN/previas/$(date +%H%M%S)"; mkdir -p "$d"
        mv "$RUN"/*.log "$d"/ 2>/dev/null
        mv "$RUN"/*.out "$d"/ 2>/dev/null
        cp "$RUN"/offload.dat "$d"/ 2>/dev/null
    fi
    rm -rf "$RUN/storage/"* "$RUN/offload.dat"      # estado limpio para la proxima corrida
    echo "Modulos detenidos y estado limpio"
}

modulos_locales() {   # modulos que le tocan a esta VM segun maquinas.env
    [ "$MI_IP" = "$STORAGE_HOST" ] && echo storage
    [ "$MI_IP" = "$PLACA_HOST" ] && echo placa
    [ "$MI_IP" = "$PLANIFICADOR_HOST" ] && echo planificador
    for c in $CORES; do [ "$MI_IP" = "${c#*@}" ] && { echo core; break; }; done
}

# ---------- subcomandos ----------
correr() {
    # Journal: si ya hay estado de una corrida, correr lo BORRARIA. Pide limpiar a proposito (parar) para no pisar una recuperacion.
    if [ "$PRUEBA" = journal ] && [ -n "$(ls -A "$RUN/storage" 2>/dev/null)" ]; then
        echo "Ya hay estado de Journal en $RUN/storage. correr lo borraria."
        echo "  - Para seguir la prueba (recuperacion/verificacion): cortar, storage, reanudar."
        echo "  - Para empezar de cero: ./prueba.sh parar $PRUEBA $CORRIDA   y despues correr."
        exit 1
    fi
    parar || exit 1
    usar_configs
    for m in $(modulos_locales); do          # solo los modulos de esta VM (cada VM compila los suyos)
        [ -x "$REPO/$m/bin/$m" ] || { echo "Falta $REPO/$m/bin/$m: corre ./prueba.sh desplegar"; exit 1; }
    done
    [ "$MI_IP" = "$STORAGE_HOST" ] && lanzar storage "$REPO/storage/bin/storage storage.config"
    [ "$MI_IP" = "$PLACA_HOST" ] && lanzar placa "$REPO/placa/bin/placa placa.config"
    if [ "$MI_IP" = "$PLANIFICADOR_HOST" ]; then
        esperar "$PLACA_HOST" "$PUERTO_PLACA" placa && esperar "$STORAGE_HOST" "$PUERTO_STORAGE" storage || exit 1
        lanzar planificador "$REPO/planificador/bin/planificador planificador.config $JOB"
    fi
    for c in $CORES; do                      # cada entrada es id@ip
        id=${c%@*}; host=${c#*@}
        [ "$MI_IP" = "$host" ] || continue
        esperar "$PLANIFICADOR_HOST" "$PUERTO_PLANIFICADOR" planificador && esperar "$PLACA_HOST" "$PUERTO_PLACA" placa || exit 1
        lanzar "core$id" "$REPO/core/bin/core core.config $id"
    done
}

conectar_core() {      # core <id>: conecta (o reconecta) un Core en esta VM sin tocar el resto
    [ -n "${1:-}" ] || { echo "Falta el id del Core"; exit 1; }
    usar_configs
    pkill -9 -f "core.config $1\$" 2>/dev/null      # si ese Core ya estaba, se reemplaza
    esperar "$PLANIFICADOR_HOST" "$PUERTO_PLANIFICADOR" planificador && esperar "$PLACA_HOST" "$PUERTO_PLACA" placa || exit 1
    lanzar "core$1" "$REPO/core/bin/core core.config $1"
}

sacar_core() {  # sacar-core <id>: finaliza ese Core con kill -9 (simula una caida)
    [ -n "${1:-}" ] || { echo "Falta el id del Core"; exit 1; }
    pkill -9 -f "core.config $1\$" && echo "Core $1 finalizado" || echo "No hay un Core $1 en esta VM"
}

desplegar() {   # clona el repo, instala la commons y compila SOLO los modulos de esta VM, usando so-deploy
    local p=()
    [ "$MI_IP" = "$STORAGE_HOST" ] && p+=(-p=storage)
    [ "$MI_IP" = "$PLACA_HOST" ] && p+=(-p=placa)
    [ "$MI_IP" = "$PLANIFICADOR_HOST" ] && p+=(-p=planificador)
    for c in $CORES; do [ "$MI_IP" = "${c#*@}" ] && { p+=(-p=core); break; }; done
    [ "${#p[@]}" -gt 0 ] || { echo "La IP de esta VM ($MI_IP) no aparece en $ENV"; exit 1; }
    # tmux: cada modulo en su ventana, para verlo en vivo y escribirle (Labeler, consolas)
    command -v tmux >/dev/null || sudo apt-get install -y tmux ||
        echo "No se pudo instalar tmux: los modulos van a correr sin teclado"
    [ -d "$SODEPLOY" ] || git clone https://github.com/sisoputnfrba/so-deploy.git "$SODEPLOY" || exit 1
    # so-deploy instala la commons solo y clona el repo de sisoputnfrba (pide usuario y token). Deja el repo en $(dirname REPO)
    "$SODEPLOY/deploy.sh" -t="$(dirname "$REPO")" "${p[@]}" "$(basename "$REPO")" || exit 1
    # Jobs (.asm) y datos de la catedra: la Placa usa scripts/ y el Planificador usa datos/
    [ -d "$PRUEBAS" ] || git clone https://github.com/sisoputnfrba/entrenados-pruebas.git "$(dirname "$PRUEBAS")" || exit 1
    # Deja al dia ESTA copia del script con la del repo recien clonado (cp + mv: no pisa el archivo que se esta ejecutando)
    local nuevo="$REPO/scripts/prueba.sh" yo; yo=$(readlink -f "$0")
    if [ -f "$nuevo" ] && [ "$yo" != "$(readlink -f "$nuevo")" ] && ! cmp -s "$nuevo" "$yo"; then
        cp "$nuevo" "$yo.nuevo" && chmod +x "$yo.nuevo" && mv "$yo.nuevo" "$yo" && echo "prueba.sh actualizado desde el repo"
    fi
}

# ---------- flujo de Journal (kill -9 al Storage y recuperacion): NO borran el estado ----------
matar_storage() {   # matar-storage: kill -9 al Storage de esta VM (el corte de la prueba)
    pkill -9 -x storage && echo "Storage finalizado con kill -9" || echo "No hay un Storage en esta VM"
}

cortar() {          # cortar: corta Placa, Planificador y Core de esta VM (Ctrl+C y, si no sale, kill -9). NO toca el Storage ni borra nada
    for m in placa planificador core; do pkill -INT -x "$m" 2>/dev/null; done
    sleep 2
    for m in placa planificador core; do pkill -9 -x "$m" 2>/dev/null; done
    echo "Placa, Planificador y Core de esta VM cortados (el estado de la corrida queda intacto)"
}

storage_frente() {  # storage <prueba> <corrida>: levanta SOLO el Storage, en esta ventana (para LS / CAT), con el estado existente
    [ "$MI_IP" = "$STORAGE_HOST" ] || { echo "El Storage no esta en esta VM (esta en $STORAGE_HOST)"; exit 1; }
    pgrep -x storage >/dev/null && { echo "Ya hay un Storage corriendo: cortalo (Ctrl+C en su ventana) o ./prueba.sh matar-storage"; exit 1; }
    usar_configs
    [ -x "$REPO/storage/bin/storage" ] || { echo "Falta $REPO/storage/bin/storage: corre ./prueba.sh desplegar"; exit 1; }
    cd "$RUN" && exec "$REPO/storage/bin/storage" storage.config
}

reanudar() {        # reanudar <prueba> <corrida> [job.asm]: levanta Placa, Planificador y Core de esta VM SIN limpiar nada
    usar_configs                         # el Storage ya esta corriendo (storage_frente); aca no se lanza
    [ -n "${1:-}" ] && JOB=$1            # ej. JOURNAL_VERIFICAR_A.asm
    RESUME=1
    for m in $(modulos_locales); do
        [ "$m" = storage ] && continue
        [ -x "$REPO/$m/bin/$m" ] || { echo "Falta $REPO/$m/bin/$m: corre ./prueba.sh desplegar"; exit 1; }
    done
    [ "$MI_IP" = "$PLACA_HOST" ] && lanzar placa "$REPO/placa/bin/placa placa.config"
    if [ "$MI_IP" = "$PLANIFICADOR_HOST" ]; then
        esperar "$PLACA_HOST" "$PUERTO_PLACA" placa && esperar "$STORAGE_HOST" "$PUERTO_STORAGE" storage || exit 1
        lanzar planificador "$REPO/planificador/bin/planificador planificador.config $JOB"
    fi
    for c in $CORES; do
        id=${c%@*}; host=${c#*@}
        [ "$MI_IP" = "$host" ] || continue
        esperar "$PLANIFICADOR_HOST" "$PUERTO_PLANIFICADOR" planificador && esperar "$PLACA_HOST" "$PUERTO_PLACA" placa || exit 1
        lanzar "core$id" "$REPO/core/bin/core core.config $id"
    done
}

compilar() {
    for m in storage placa planificador core; do (cd "$REPO/$m" && make) || exit 1; done
}

# ---------- ver la corrida en vivo ----------
ver() {             # ver: entra a la sesion de tmux de esta VM (una ventana por modulo, en vivo y con teclado)
    command -v tmux >/dev/null || { echo "tmux no esta instalado (sudo apt install tmux)"; exit 1; }
    tmux has-session -t "$SESION" 2>/dev/null || { echo "No hay modulos corriendo en esta VM"; exit 1; }
    echo "Ctrl+b w: elegir modulo | Ctrl+b d: salir sin cortar nada"; sleep 1
    [ -n "${TMUX:-}" ] && exec tmux switch-client -t "$SESION"   # ya adentro de otro tmux
    exec tmux attach -t "$SESION"
}

logs() {            # logs <prueba> <corrida>: sigue en vivo los logs de los modulos de esta VM
    cd "$RUN" 2>/dev/null && compgen -G "*.log" >/dev/null || { echo "No hay logs en $RUN"; exit 1; }
    exec tail -n 20 -f ./*.log
}

verificar() {
    cd "$RUN" || exit 1
    echo "Jobs finalizados: $(grep -c 'finalizó su ejecución' planificador.log 2>/dev/null)"
    echo "Desalojos por quantum: $(grep -c 'Desalojado por fin de quantum' planificador.log 2>/dev/null)"
    echo "Interrupciones recibidas por Core: $(cat core_*.log 2>/dev/null | grep -c 'Interrupción recibida')"
    # Se ignoran los "Handshake invalido": son los chequeos de puerto de este script, no errores reales
    echo "Lineas con error (sin los chequeos de puerto):"
    grep -i 'error' ./*.log 2>/dev/null | grep -vi 'handshake' | head -20 || true
    grep -qi 'error' ./*.log 2>/dev/null && ! grep -i 'error' ./*.log | grep -vqi 'handshake' && echo "  ninguna"
}

case "$SUB" in
    desplegar)  desplegar ;;
    compilar)   compilar ;;
    correr)     correr ;;
    parar)      parar ;;
    verificar)  verificar ;;
    core)       conectar_core "${4:-}" ;;
    sacar-core) sacar_core "${4:-}" ;;
    matar-storage) matar_storage ;;
    cortar)     cortar ;;
    storage)    storage_frente ;;
    reanudar)   reanudar "${4:-}" ;;
    ver)        ver ;;
    logs)       logs ;;
    *) sed -n '2,/^$/p' "$0"; exit 1 ;;
esac
