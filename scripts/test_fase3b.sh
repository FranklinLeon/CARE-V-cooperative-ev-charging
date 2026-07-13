#!/bin/bash
# test_fase3b.sh — analiza distribucion v/T del beaconing adaptativo (ventana mas larga)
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
  -c UnicastMultihop --sim-time-limit=120s --debug-on-errors=false \
  --result-dir=/tmp/f3b \
  '--*.node[*].appl.sendEvBsm=true' \
  '--*.node[*].appl.debugNnt=true' \
  > /tmp/f3b.log 2>&1 || true

echo "=== Velocidades distintas observadas (top 12) ==="
grep -o "BSM-T v=[0-9.]*" /tmp/f3b.log | sort | uniq -c | sort -rn | head -12
echo "=== Lineas con v > 1 m/s (muestra) ==="
grep "BSM-T v=[1-9]" /tmp/f3b.log | head -8 || echo "NINGUNA - problema con curSpeed"
echo "=== T distintos observados ==="
grep -o "T=[0-9.]* s$" /tmp/f3b.log | sort | uniq -c | sort -rn | head -10
