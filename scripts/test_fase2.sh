#!/bin/bash
# test_fase2.sh — verifica que la NNT se puebla en EVChargingApp y RSUChargingManager
set -e
export OPP_ENV_VERSION=1
export OMNETPP_ROOT=/root/vanet/omnetpp-6.3.0
source /root/vanet/omnetpp-6.3.0/setenv -q
export LD_LIBRARY_PATH=/root/vanet/omnetpp-6.3.0/lib:$LD_LIBRARY_PATH

python3 /root/vanet/veins/bin/veins_launchd -c sumo -p 9999 >/tmp/launchd.log 2>&1 &
sleep 3

cd /root/vanet/veins/examples/reto_mapa_grande
python3 /root/vanet/veins/bin/veins_run -M release -- -u Cmdenv \
  --cmdenv-express-mode=false --cmdenv-log-level=detail \
  -c UnicastMultihop --sim-time-limit=30s --debug-on-errors=false \
  --result-dir=/tmp/f2 \
  '--*.node[*].appl.sendEvBsm=true' \
  '--*.node[*].appl.debugNnt=true' \
  '--*.rsu[*].appl.debugNnt=true' \
  > /tmp/f2.log 2>&1 || true

echo "=== Tablas NNT impresas (lado EV) ==="
grep -c "EVAPP" /tmp/f2.log || echo 0
echo "=== Tablas NNT impresas (lado RSU) ==="
grep -c "RSU-NNT" /tmp/f2.log || echo 0
echo "=== Muestra de una tabla del EV (con entrada rsu si hay ancla) ==="
grep -B1 -A8 -m1 "EVAPP" /tmp/f2.log || echo "sin tablas EV"
echo "=== Muestra de una tabla del RSU ==="
grep -B1 -A8 -m1 "RSU-NNT" /tmp/f2.log || echo "sin tablas RSU"
echo "=== Entradas tipo rsu en tablas de EVs (ancla RSU aprendida) ==="
grep -A6 "EVAPP" /tmp/f2.log | grep -c "rsu" || echo 0
echo "=== Errores ==="
grep -i -m3 "error" /tmp/f2.log || echo "ninguno"
