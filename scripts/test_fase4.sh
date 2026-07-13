#!/bin/bash
# test_fase4.sh — verifica Alg.1 ida: HELP_REQUEST multi-salto llega al RSU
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
  '--**.scalar-recording=true' \
  --result-dir=/root/vanet/tmp_results/f4 \
  '--*.node[*].appl.commStrategy="carev"' \
  '--*.node[*].appl.debugNnt=true' \
  > /tmp/f4.log 2>&1 || true

echo "=== HELP_REQUEST generados ==="
grep -c "HELP_REQUEST reqId" /tmp/f4.log || echo 0
echo "=== Prioridades (muestra) ==="
grep -o "HELP_REQUEST reqId=[0-9]* prio=[01]" /tmp/f4.log | awk -F'prio=' '{print $2}' | sort | uniq -c
echo "=== CSR llegados al RSU (por numero de saltos) ==="
grep -o "CSR de EV [0-9]*  SoC=[0-9.]*%  hops=[0-9]*" /tmp/f4.log | grep -o "hops=[0-9]*" | sort | uniq -c | sort -k2 -t=
echo "=== Eventos de custodia DTN ==="
grep -c "DTN custodia" /tmp/f4.log || echo 0
echo "=== Archivos de resultados ==="
ls -la /root/vanet/tmp_results/f4/ 2>/dev/null || echo "sin result-dir"
echo "=== Escalares CARE-V (suma sobre todos los nodos) ==="
for S in csrSent helpForwarded custodyStored custodyDelivered custodyExpired custodyTimeSum; do
  V=$(grep -h "$S" /root/vanet/tmp_results/f4/*.sca 2>/dev/null | awk '{s+=$NF} END {print s+0}')
  echo "$S = $V"
done
echo "=== Errores runtime ==="
grep -i -m3 "runtime error\|cRuntimeError" /tmp/f4.log || echo "ninguno"
