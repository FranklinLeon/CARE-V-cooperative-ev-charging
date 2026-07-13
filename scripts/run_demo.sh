#!/bin/bash
# run_demo.sh — Escenario DEMO: ciclo de vida completo comprimido (~300-400s sim)
# Cargador 350 kW + no-show agil => se ve TODO: solicitud multi-salto, vuelta,
# ACK, ARRIVAL->OCCUPIED, ETF, no-show, cola de criticos, carga completa->FREE,
# cola servida de nuevo. Imprime el "guion" cronologico sin ruido de beacons.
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
  -c CAREVDemo --sim-time-limit=400s --debug-on-errors=false \
  '--**.scalar-recording=true' \
  --result-dir=/root/vanet/tmp_results/demo \
  > /root/vanet/logs/demo.log 2>&1 || true

L=/root/vanet/logs/demo.log
echo "============================================================"
echo " EL GUION DE LA DEMO (eventos de servicio, en orden)"
echo "============================================================"
grep -E "HELP_REQUEST|CSR de EV|CSReply|REJECT|ACK de EV|ARRIVAL de EV .* recibido|llego|OCCUPIED|no-show|encolado|sirviendo de la cola|completo su carga|custodia" $L \
  | grep -v "BSM-T" | head -120
echo "============================================================"
echo " RESUMEN"
echo "============================================================"
echo "Solicitudes:            $(grep -c 'HELP_REQUEST' $L || echo 0)"
echo "Llegadas al RSU:        $(grep -c 'CSR de EV' $L || echo 0)"
echo "Multi-salto (hops>=1):  $(grep -c 'CSR de EV.*hops=[1-9]' $L || echo 0)"
echo "Recomendaciones dadas:  $(grep -c ' CSReply EV' $L || echo 0)"
echo "Entregadas al EV:       $(grep -c 'CSReply recibido' $L || echo 0)"
echo "ACK e2e:                $(grep -c 'ACK de EV' $L || echo 0)"
echo "OCCUPIED (ARRIVAL ok):  $(grep -c 'OCCUPIED, ETF' $L || echo 0)"
echo "Cargas COMPLETADAS:     $(grep -c 'completo su carga' $L || echo 0)"
echo "No-shows:               $(grep -c 'no-show' $L || echo 0)"
echo "Criticos encolados:     $(grep -c 'encolado' $L || echo 0)"
echo "Servidos de la cola:    $(grep -c 'sirviendo de la cola' $L || echo 0)"
echo "Errores runtime:        $(grep -ci 'runtime error' $L || echo 0)"
echo ""
echo "Log completo en C:\\vanet\\logs\\demo.log (sin beacons: filtrar BSM-T)"
