#!/bin/bash
# verify_headless.sh — corrida headless de CAREVProto para VERIFICAR que la
# ejecucion sin GUI (Cmdenv) reproduce byte a byte el contenido del protocolo.
# Reproduce el prefijo "INFO: " del log de referencia para permitir un diff limpio.
# Uso: docker run --rm -v "C:/vanet:/root/vanet" oppveinsumo bash /root/vanet/verify_headless.sh [segundos]
set -e
SIMTIME=${1:-22}
export OPP_ENV_VERSION=1
export OMNETPP_ROOT=/root/vanet/omnetpp-6.3.0
source /root/vanet/omnetpp-6.3.0/setenv -q
export LD_LIBRARY_PATH=/root/vanet/omnetpp-6.3.0/lib:$LD_LIBRARY_PATH

mkdir -p /root/vanet/logs
python3 /root/vanet/veins/bin/veins_launchd -c sumo -p 9999 >/root/vanet/logs/launchd.log 2>&1 &
sleep 3

cd /root/vanet/veins/examples/reto_mapa_grande
python3 /root/vanet/veins/bin/veins_run -M release -- -u Cmdenv \
  --cmdenv-express-mode=false --cmdenv-log-level=info \
  --cmdenv-event-banners=false --cmdenv-log-prefix="INFO: " \
  -c CAREVProto --sim-time-limit=${SIMTIME}s --debug-on-errors=false \
  > /root/vanet/logs/verify_headless.log 2>&1 || true

echo "done: $(wc -l < /root/vanet/logs/verify_headless.log) lineas en verify_headless.log"
