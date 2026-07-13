#!/bin/bash
# test_fase5.sh — verifica Alg.1 vuelta: RECOMMENDATION llega al EV y el ACK vuelve
set -e
export OPP_ENV_VERSION=1
export OMNETPP_ROOT=/root/vanet/omnetpp-6.3.0
source /root/vanet/omnetpp-6.3.0/setenv -q
export LD_LIBRARY_PATH=/root/vanet/omnetpp-6.3.0/lib:$LD_LIBRARY_PATH

python3 /root/vanet/veins/bin/veins_launchd -c sumo -p 9999 >/tmp/launchd.log 2>&1 &
sleep 3

cd /root/vanet/veins/examples/reto_mapa_grande
python3 /root/vanet/veins/bin/veins_run -M release -- -u Cmdenv \
  --cmdenv-express-mode=false --cmdenv-log-level=info \
  --cmdenv-event-banners=false \
  -c UnicastMultihop --sim-time-limit=120s --debug-on-errors=false \
  '--**.scalar-recording=true' \
  --result-dir=/root/vanet/tmp_results/f5 \
  '--*.node[*].appl.commStrategy="carev"' \
  > /root/vanet/logs/f5.log 2>&1 || true

L=/root/vanet/logs/f5.log
echo "=== IDA: solicitudes y llegadas al RSU ==="
echo "HELP_REQUEST generados: $(grep -c 'HELP_REQUEST reqId' $L || echo 0)"
echo "CSR en RSU por saltos:"
grep -o "hops=[0-9]*" <(grep "CSR de EV" $L) | sort | uniq -c
echo ""
echo "=== RSU: respuestas emitidas ==="
echo "CSReply (slot asignado): $(grep -c ' CSReply EV' $L || echo 0)"
echo "REJECT: $(grep -c ' REJECT EV' $L || echo 0)"
echo ""
echo "=== VUELTA: recomendaciones ENTREGADAS al EV (la metrica clave) ==="
grep -o "CSReply recibido: \S*  costo=[0-9.]*  hops=[0-9]*  latencia=[0-9.]* ms" $L || echo "ninguna"
echo "Total entregadas: $(grep -c 'CSReply recibido' $L || echo 0)"
echo ""
echo "=== ACK de regreso en el RSU (ciclo completo e2e) ==="
grep -o "ACK de EV [0-9]*  slot \S*  hops=[0-9]*" $L || echo "ninguno"
echo ""
echo "=== Custodia de respuestas en el RSU ==="
grep -c "en custodia hasta" $L || echo 0
echo ""
echo "=== Escalares (suma) ==="
for S in csrSent helpForwarded recoRelayed ackSent custodyStored custodyDelivered custodyExpired replyRouted ackReceived rsuCustodyStored rsuCustodyDelivered rsuCustodyExpired; do
  V=$(grep -h "$S" /root/vanet/tmp_results/f5/*.sca 2>/dev/null | awk '{s+=$NF} END {print s+0}')
  echo "$S = $V"
done
echo "=== Errores runtime ==="
grep -i -m3 "runtime error\|cRuntimeError" $L || echo "ninguno"
