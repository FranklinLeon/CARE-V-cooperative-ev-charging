#!/bin/bash
# run_latencia.sh — corre CARE-V y grafica latencia vs tiempo (hipotesis: baja
# al inyectarse mas autos). Ventana larga (400s) para ver la evolucion.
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
  --result-dir=/root/vanet/tmp_results/lat \
  > /root/vanet/logs/latencia.log 2>&1 || true

echo "Corrida lista. Analizando latencia vs tiempo..."
python3 plot_latencia.py /root/vanet/logs/latencia.log
echo ""
echo "Grafica: veins/examples/reto_mapa_grande/latencia_vs_tiempo.png"
