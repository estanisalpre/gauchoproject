#!/usr/bin/env bash
# Baja los repos de referencia en el commit exacto investigado.
set -euo pipefail
cd "$(dirname "$0")"
get() {
  [ -d "$1/.git" ] && { echo "ya existe: $1"; return; }
  git init -q "$1"
  git -C "$1" remote add origin "$2"
  git -C "$1" fetch -q --depth 1 origin "$3"
  git -C "$1" checkout -q --detach FETCH_HEAD
  echo "ok: $1"
}
get heavymp/hvmp-telemetry-source https://github.com/FarboundStudios/hvmp-telemetry-source ba99c8f238126614bd1f3ad21715d1731cba790d
get heavymp/launcher https://github.com/FarboundStudios/launcher fed610b67e6d8e3471ddf84a63d4c9674fa3fd57
get heavymp/scs-server https://github.com/FarboundStudios/scs-server eef0011570b1238066bbed38752f7f645ecf3797
get truckersmp/API-Documentation https://github.com/TruckersMP/API-Documentation bf5f7e9545b3f2862c88a372924988470c87e5d8
get truckersmp/API-Types https://github.com/TruckersMP/API-Types ce6372d573a03b290d6bdc352cc4d1840e4018f1
get truckersmp/Docs https://github.com/TruckersMP/Docs 453406d19c8617c1bc41b6a873ce25f0d0c6c438
get truckersmp/GameClientSDK https://github.com/TruckersMP/GameClientSDK bee3b9e2b314c2b47fee9f94635e9945a71924e1
