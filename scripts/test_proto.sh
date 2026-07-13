#!/bin/bash
# test_proto.sh — verifica que los prints de demostracion (ALG1/ALG2/BEACON) salen
set -e
export OPP_ENV_VERSION=1
export OMNETPP_ROOT=/root/vanet/omnetpp-6.3.0
source /root/vanet/omnetpp-6.3.0/setenv -q
export LD_LIBRARY_PATH=/root/vanet/omnetpp-6.3.0/lib:$LD_LIBRARY_PATH

python3 /root/vanet/veins/bin/veins_launchd -c sumo -p 9999 >/tmp/launchd.log 2>&1 &
sleep 3
cd /root/vanet/veins/examples/reto_mapa_grande
python3 /root/vanet/veins/bin/veins_run -M release -- -u Cmdenv \
  --cmdenv-express-mode=false --cmdenv-log-level=info --cmdenv-event-banners=false \
  -c CAREVProto --sim-time-limit=90s --debug-on-errors=false \
  > /root/vanet/logs/proto.log 2>&1 || true

L=/root/vanet/logs/proto.log
echo "=== Tamano log ==="; ls -la $L | awk '{print $5" bytes"}'
echo ""
echo "=== ALG1 - desglose de un HELP_REQUEST + decision de salto ==="
grep -m1 -A5 "ALG1-REQ" $L
echo ""
echo "=== ALG1 - candidatos y ganador (un ejemplo) ==="
grep -m4 "GANA vecino" $L
echo ""
echo "=== ALG1 - mecanismos de vuelta usados ==="
grep -o "mecanismo=[A-Z-]*" $L | sort | uniq -c
echo ""
echo "=== ALG2 - desglose C(i,j) por estacion (un ejemplo) ==="
grep -m3 "ALG2 RSU" $L | head -3
grep -m1 "GANA CS" $L
echo ""
echo "=== BEACON - contenido (un ejemplo) ==="
grep -m2 "BEACON EV" $L
echo ""
echo "=== Conteos ==="
echo "Lineas ALG1: $(grep -c 'ALG1' $L)"
echo "Lineas ALG2: $(grep -c 'ALG2' $L)"
echo "Lineas BEACON: $(grep -c 'BEACON EV' $L)"
echo "Errores runtime: $(grep -ci 'runtime error' $L)"
