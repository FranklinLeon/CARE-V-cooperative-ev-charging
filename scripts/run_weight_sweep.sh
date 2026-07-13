#!/bin/bash
# run_weight_sweep.sh — Analisis de sensibilidad de los pesos de F(j) (Alg. 1)
# ============================================================================
# Corre CARE-V variando UN peso a la vez (OFAT) alrededor del punto de diseno
# 0.45/0.30/0.20/0.05, mas dos extremos (equal-weight y prog-only) para mostrar
# el aporte de cada termino. Cada corrida graba escalares en results_sweep/<tag>.
# Con varias semillas produce media +/- desviacion (rigor estadistico, pend. 10.3).
#
# Uso: docker run --rm -v "C:/vanet:/root/vanet" oppveinsumo bash /root/vanet/run_weight_sweep.sh [simtime] [seeds]
#   simtime: segundos de simulacion por corrida (default 200)
#   seeds  : lista separada por espacios, entre comillas (default "0")
# Ej. barrido serio:  ... run_weight_sweep.sh 400 "0 1 2 3 4"
set -e
SIMTIME=${1:-200}
SEEDS=${2:-0}

export OPP_ENV_VERSION=1
export OMNETPP_ROOT=/root/vanet/omnetpp-6.3.0
source /root/vanet/omnetpp-6.3.0/setenv -q
export LD_LIBRARY_PATH=/root/vanet/omnetpp-6.3.0/lib:$LD_LIBRARY_PATH

# launchd persistente: veins_launchd abre una instancia SUMO por cada conexion
python3 /root/vanet/veins/bin/veins_launchd -c sumo -p 9999 >/root/vanet/logs/launchd.log 2>&1 &
LAUNCHD_PID=$!
sleep 3
cd /root/vanet/veins/examples/reto_mapa_grande

# tag        wProg wLet wAlign wPenal   (F(j) = wProg*prog + wLet*LET + wAlign*align - wPenal*penalSoC)
RUNS=(
  "base       0.45 0.30 0.20 0.05"   # punto de diseno (propuesta 8.2)
  "prog_lo    0.30 0.30 0.20 0.05"   # OFAT progreso -
  "prog_hi    0.60 0.30 0.20 0.05"   # OFAT progreso +
  "let_lo     0.45 0.15 0.20 0.05"   # OFAT LET -
  "let_hi     0.45 0.45 0.20 0.05"   # OFAT LET +
  "align_lo   0.45 0.30 0.10 0.05"   # OFAT alineacion -
  "align_hi   0.45 0.30 0.35 0.05"   # OFAT alineacion +
  "penal_lo   0.45 0.30 0.20 0.00"   # OFAT penalSoC - (sin penalizacion)
  "penal_hi   0.45 0.30 0.20 0.15"   # OFAT penalSoC +
  "equal      0.33 0.33 0.34 0.05"   # peso igual (baseline ingenuo)
  "prog_only  1.00 0.00 0.00 0.00"   # greedy puro por distancia (aisla LET+align)
)

echo "== Barrido de pesos F(j) | simtime=${SIMTIME}s | seeds=[${SEEDS}] =="
for entry in "${RUNS[@]}"; do
  set -- $entry
  tag=$1; wp=$2; wl=$3; wa=$4; wpe=$5
  for seed in $SEEDS; do
    outdir="/root/vanet/results_sweep/${tag}_s${seed}"
    rm -rf "$outdir"; mkdir -p "$outdir"
    echo "  -> ${tag}  (Wp=$wp Wl=$wl Wa=$wa Wpe=$wpe)  seed=$seed"
    python3 /root/vanet/veins/bin/veins_run -M release -- -u Cmdenv \
      --cmdenv-express-mode=true \
      -c CAREV --sim-time-limit=${SIMTIME}s --debug-on-errors=false \
      --seed-set=$seed \
      '--**.scalar-recording=true' \
      --result-dir="$outdir" \
      "--*.node[*].appl.fWprog=$wp"  "--*.node[*].appl.fWlet=$wl" \
      "--*.node[*].appl.fWalign=$wa" "--*.node[*].appl.fWpenal=$wpe" \
      "--*.rsu[*].appl.fWprog=$wp"   "--*.rsu[*].appl.fWlet=$wl" \
      "--*.rsu[*].appl.fWalign=$wa" \
      > "$outdir/run.log" 2>&1 || echo "     [AVISO] corrida $tag seed $seed devolvio error (ver run.log)"
  done
done

kill $LAUNCHD_PID 2>/dev/null || true
echo "== Barrido terminado. Analiza con: python3 analyze_sweep.py =="
