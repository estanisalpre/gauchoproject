#!/usr/bin/env bash
# Desde WSL: pruebas unitarias + dos juegos simulados en Windows contra el servidor local.
# Requiere haber corrido build.bat.
set -euo pipefail
cd "$(dirname "$0")/../build"
chmod +x ./*.exe
./core_test.exe scene.bmp
ip=$(hostname -I | awk '{print $1}')
# En disco de Windows: la API de .ini no lee rutas \\\\wsl.localhost
home="$(wslpath "$(cd /mnt/c && cmd.exe /c 'echo %TEMP%' | tr -d '\r')")/gaucho-e2e"
mkdir -p "$home"
for n in Ana Beto; do
  mkdir -p "$home/$n"
  printf '[gaucho]\r\nserver=%s\r\nport=4790\r\nname=%s\r\n' "$ip" "$n" > "$home/$n/gaucho.ini"
done
GAUCHO_UDP_PORT=4790 GAUCHO_HTTP_PORT=4791 node ../../gaucho-server/src/main.ts > "$home/server.log" 2>&1 &
server=$!
trap 'kill $server 2>/dev/null || true' EXIT
sleep 1
run() { WSLENV=GAUCHO_HOME GAUCHO_HOME=$(wslpath -w "$home/$1") ./fake_game.exe gaucho.dll "$2" "$3"; }
run Ana 9 100 & a=$!
run Beto 3 120 & b=$!
node ../test/parts.ts 4790 & c=$!
sleep 2
curl -sf localhost:4791/players; echo
wait $a; wait $b; wait $c
tail -n +1 "$home"/server.log "$home"/*/gaucho.log
grep -q "Aparece.*Beto" "$home"/Ana/gaucho.log
grep -q "Se fue.*Beto" "$home"/Ana/gaucho.log
grep -q "Aparece.*Ana" "$home"/Beto/gaucho.log
grep -q "Piezas de.*camion: version 000000a1" "$home"/Ana/gaucho.log
grep -q "Piezas de.*acoplado: version 000000a2" "$home"/Ana/gaucho.log
grep -q "Piezas de.*camion: version 000000a3" "$home"/Ana/gaucho.log
test "$(grep -c "Piezas de" "$home"/Ana/gaucho.log)" = 3  # cada version llega una sola vez
grep -q "Plugin descargado" "$home"/Beto/gaucho.log
echo "e2e: ok"
