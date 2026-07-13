#!/bin/bash
# build_carev.sh — regenera mensajes y recompila libveins (uso: docker + mount C:/vanet)
set -e
export OPP_ENV_VERSION=1
export OMNETPP_ROOT=/root/vanet/omnetpp-6.3.0
source /root/vanet/omnetpp-6.3.0/setenv -q
export LD_LIBRARY_PATH=/root/vanet/omnetpp-6.3.0/lib:$LD_LIBRARY_PATH

cd /root/vanet/veins/src/veins/modules/application/traci
opp_msgtool --msg6 -I /root/vanet/veins/src EVChargingMsg.msg
echo "=== MSG regenerado ==="

cd /root/vanet/veins
make MODE=release -j4 2>&1 | tee /tmp/build.log | grep -E "error:" && { echo "=== BUILD FALLO ==="; exit 1; }
tail -3 /tmp/build.log
echo "=== BUILD OK ==="
