#!/bin/bash
# run_carev_log.sh — corre CARE-V (headless) y guarda el log COMPLETO en
# C:\vanet\logs\carev_run.log para revisarlo despues con calma.
# Uso: docker run --rm -v "C:/vanet:/root/vanet" oppveinsumo bash /root/vanet/run_carev_log.sh [segundos]
set -e
SIMTIME=${1:-120}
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
  --cmdenv-event-banners=false \
  -c UnicastMultihop --sim-time-limit=${SIMTIME}s --debug-on-errors=false \
  '--**.scalar-recording=true' \
  --result-dir=/root/vanet/tmp_results/carev \
  '--*.node[*].appl.commStrategy="carev"' \
  '--*.node[*].appl.debugNnt=false' \
  '--*.rsu[*].appl.debugNnt=false' \
  > /root/vanet/logs/carev_run.log 2>&1 || true

echo "Log guardado: $(ls -la /root/vanet/logs/carev_run.log)"
echo "Lineas totales: $(wc -l < /root/vanet/logs/carev_run.log)"
