#!/bin/bash
# test_fase3.sh — verifica beaconing adaptativo: T debe variar con la velocidad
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
  -c UnicastMultihop --sim-time-limit=60s --debug-on-errors=false \
  --result-dir=/tmp/f3 \
  '--*.node[*].appl.sendEvBsm=true' \
  '--*.node[*].appl.debugNnt=true' \
  > /tmp/f3.log 2>&1 || true

echo "=== Muestras BSM-T (velocidad -> intervalo) ==="
grep -o "BSM-T v=[0-9.]* m/s  N=[0-9]*  T=[0-9.]* s" /tmp/f3.log | sort -t= -k2 -n | awk 'NR % 40 == 1' | head -15
echo "=== Rango de T observado ==="
grep -o "T=[0-9.]* s" /tmp/f3.log | sort -u -t= -k2 -n | head -3
grep -o "T=[0-9.]* s" /tmp/f3.log | sort -u -t= -k2 -n | tail -3
echo "=== Total de BSMs enviados ==="
grep -c "BSM-T" /tmp/f3.log || echo 0
