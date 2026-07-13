#!/bin/bash
# run_comparison.sh — Fase 7: corre las 4 estrategias con la MISMA distribucion
# de baterias (no tocar rutas.rou.xml entre corridas) y guarda escalares.
# Ventana: 400 s (los efectos DTN/expiracion/cola necesitan tiempo).
# Uso: docker run --rm -v "C:/vanet:/root/vanet" oppveinsumo bash /root/vanet/run_comparison.sh
set -e
export OPP_ENV_VERSION=1
export OMNETPP_ROOT=/root/vanet/omnetpp-6.3.0
source /root/vanet/omnetpp-6.3.0/setenv -q
export LD_LIBRARY_PATH=/root/vanet/omnetpp-6.3.0/lib:$LD_LIBRARY_PATH

cd /root/vanet/veins/examples/reto_mapa_grande
mkdir -p results_cmp

for CFG in Flooding UnicastMultihop CAREV CAREVnoDTN; do
    case $CFG in
        Flooding)        DIR=results_cmp/flood ;;
        UnicastMultihop) DIR=results_cmp/unicast ;;
        CAREV)           DIR=results_cmp/carev ;;
        CAREVnoDTN)      DIR=results_cmp/carev_nodtn ;;
    esac
    echo "===================================================="
    echo ">>> $CFG -> $DIR"
    echo "===================================================="
    # sumo daemon nuevo por corrida (evita estados colgados)
    python3 /root/vanet/veins/bin/veins_launchd -c sumo -p 9999 >/tmp/launchd.log 2>&1 &
    LPID=$!
    sleep 3
    python3 /root/vanet/veins/bin/veins_run -M release -- -u Cmdenv \
        -c $CFG --sim-time-limit=400s --debug-on-errors=false \
        '--**.scalar-recording=true' \
        --result-dir=$DIR \
        2>&1 | tail -3
    kill $LPID 2>/dev/null || true
    sleep 1
done
echo "===================================================="
echo "Corridas completas. Generando tabla comparativa..."
python3 compare_carev.py
