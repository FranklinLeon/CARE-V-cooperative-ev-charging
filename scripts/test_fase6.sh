#!/bin/bash
# test_fase6.sh — verifica Alg.2: ARRIVAL/OCCUPIED, ETF, no-show, cola de criticos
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
  -c UnicastMultihop --sim-time-limit=400s --debug-on-errors=false \
  '--**.scalar-recording=true' \
  --result-dir=/root/vanet/tmp_results/f6 \
  '--*.node[*].appl.commStrategy="carev"' \
  '--*.node[*].nic.mac1609_4.useAcks=true' \
  '--*.rsu[*].nic.mac1609_4.useAcks=true' \
  '--*.node[*].nic.mac1609_4.useServiceChannel=false' \
  '--*.rsu[*].nic.mac1609_4.useServiceChannel=false' \
  > /root/vanet/logs/f6.log 2>&1 || true

L=/root/vanet/logs/f6.log
echo "=== Tamano del log (verificar mejora de verbosidad) ==="
ls -la $L | awk '{print $5" bytes"}'
echo ""
echo "=== CICLO FISICO: llegadas y ocupacion ==="
echo "ARRIVAL enviados (EV, 1er salto): $(grep -c 'ARRIVAL de EV.*-> nh' $L || echo 0)"
echo "ARRIVAL en relays: $(grep -c 'recibi ARRIVAL' $L || echo 0)"
echo "ARRIVAL llegados al RSU: $(grep -c 'ARRIVAL de EV.*recibido (hops' $L || echo 0)"
grep -o "llego (SoC=[0-9.]*%): slot \S* -> OCCUPIED, ETF=[0-9.]* s" $L | head -8
echo "OCCUPIED activados: $(grep -c 'OCCUPIED, ETF=' $L || echo 0)"
echo ""
echo "=== NO-SHOW: reservas expiradas ==="
grep -o "no-show: reserva de EV [0-9]* en \S* expiro" $L | head -6
echo "Total no-shows: $(grep -c 'no-show: reserva' $L || echo 0)"
echo ""
echo "=== COLA DE CRITICOS ==="
grep -o "CRITICO sin slot -> encolado (posicion [0-9]*)" $L | head -6
echo "Encolados: $(grep -c 'CRITICO sin slot' $L || echo 0)"
grep -o "sirviendo de la cola a EV [0-9]* (espero [0-9.]* s)" $L | head -6
echo "Servidos de la cola: $(grep -c 'sirviendo de la cola' $L || echo 0)"
echo ""
echo "=== REJECT con sugerencia (solo no-criticos) ==="
grep -o "REJECT EV [0-9]* (sugerencia \S*, espera ~[0-9.]* s)" $L | head -4
echo ""
echo "=== Carga completa (OCCUPIED->FREE por ETF) ==="
grep -c "completo su carga" $L || echo 0
echo ""
echo "=== VUELTA sigue sana ==="
echo "CSReply entregadas: $(grep -c 'CSReply recibido' $L || echo 0)  |  ACKs en RSU: $(grep -c 'ACK de EV' $L || echo 0)"
echo ""
echo "=== Escalares clave ==="
for S in assignedOk rejected noShow queuedCritical queueServed slotsFreed arrivals ackReceived replyRouted; do
  V=$(grep -h " $S " /root/vanet/tmp_results/f6/*.sca 2>/dev/null | awk '{s+=$NF} END {print s+0}')
  echo "$S = $V"
done
echo "=== Errores runtime ==="
grep -i -m3 "runtime error\|cRuntimeError" $L || echo "ninguno"
