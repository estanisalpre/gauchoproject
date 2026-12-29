#!/usr/bin/env bash
# Arma build/gaucho-pc2 para instalar el plugin en otra PC. Uso: ./pack.sh <IP del servidor>
set -euo pipefail
cd "$(dirname "$0")"
server="${1:?Uso: ./pack.sh <IP del servidor>}"
mkdir -p build/gaucho-pc2
cp build/gaucho.dll install/instalar.ps1 install/instalar.bat build/gaucho-pc2/
printf '%s\r\n' "$server" > build/gaucho-pc2/servidor.txt
