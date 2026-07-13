#!/usr/bin/env python3
"""
parse_results.py — Extrae metricas reales de un .sca de OMNeT++/Veins (Parte 3)
==============================================================================
Agrega los escalares de una corrida (Flooding o UnicastMultihop) y calcula las
metricas de la Tabla 1.5: overhead, PDR, colisiones MAC y slots asignados.

Uso:  python3 parse_results.py results_flood
"""
import sys
import glob
import os

SIM_TIME_S = 120.0   # ventana de la corrida (--sim-time-limit)


def load_scalars(result_dir):
    """Devuelve lista de (module, name, value) de todos los *.sca del dir."""
    rows = []
    for path in glob.glob(os.path.join(result_dir, "*.sca")):
        with open(path) as f:
            for line in f:
                if not line.startswith("scalar "):
                    continue
                # formato: scalar <module> <name> <value>
                parts = line.split(None, 3)
                if len(parts) < 4:
                    continue
                _, module, name, value = parts
                try:
                    rows.append((module, name, float(value)))
                except ValueError:
                    pass
    return rows


def agg(rows, name, module_filter=None):
    """Suma de un escalar `name` sobre los modulos (opcional filtro substring)."""
    total = 0.0
    for module, n, v in rows:
        if n == name and (module_filter is None or module_filter in module):
            total += v
    return total


def metrics(result_dir):
    rows = load_scalars(result_dir)

    # --- App (mis scalars) ---
    csr_sent     = agg(rows, "csrSent")            # CSR originales (EVs)
    csr_relayed  = agg(rows, "csrRelayed")         # retransmisiones (flooding)
    csr_received = agg(rows, "csrReceived", "rsu") # CSR que llegaron al RSU
    cs_reply     = agg(rows, "csReplySent", "rsu")
    assigned     = agg(rows, "assignedOk", "rsu")
    rejected     = agg(rows, "rejected", "rsu")
    latency_sum  = agg(rows, "latencySum")
    latency_cnt  = agg(rows, "latencyCount")
    latency_ms   = (latency_sum / latency_cnt * 1000.0) if latency_cnt > 0 else 0.0

    # --- MAC (Veins) ---
    sent_pkts    = agg(rows, "SentPackets")
    rcv_bcast    = agg(rows, "ReceivedBroadcasts")
    rcv_unicast  = agg(rows, "ReceivedUnicastPackets")
    snir_lost    = agg(rows, "SNIRLostPackets")    # colisiones / perdidas por SNIR
    total_lost   = agg(rows, "TotalLostPackets")

    # --- Metricas derivadas (Tabla 1.5) ---
    app_pkts = csr_sent + csr_relayed + cs_reply
    overhead_pps = app_pkts / SIM_TIME_S
    # PDR a nivel MAC: recibidos / (recibidos + perdidos)
    received = rcv_bcast + rcv_unicast
    pdr = (received / (received + total_lost) * 100.0) if (received + total_lost) > 0 else 0.0
    # PDR del servicio: CSReply emitidos / CSR generados
    service_pdr = (cs_reply / csr_sent * 100.0) if csr_sent > 0 else 0.0

    return {
        "csr_sent": csr_sent, "csr_relayed": csr_relayed,
        "csr_received": csr_received, "cs_reply": cs_reply,
        "assigned": assigned, "rejected": rejected,
        "sent_pkts": sent_pkts, "received": received,
        "snir_lost": snir_lost, "total_lost": total_lost,
        "overhead_pps": overhead_pps, "pdr_mac": pdr,
        "service_pdr": service_pdr, "latency_ms": latency_ms,
    }


def main():
    d = sys.argv[1] if len(sys.argv) > 1 else "results_flood"
    m = metrics(d)
    print("=== Metricas reales de '{}' (ventana {:.0f}s) ===".format(d, SIM_TIME_S))
    print("  CSR generados (EVs)     : {:.0f}".format(m["csr_sent"]))
    print("  CSR retransmitidos      : {:.0f}".format(m["csr_relayed"]))
    print("  CSR recibidos en RSU    : {:.0f}".format(m["csr_received"]))
    print("  CSReply enviados        : {:.0f}".format(m["cs_reply"]))
    print("  Slots asignados (OK)    : {:.0f}".format(m["assigned"]))
    print("  Rechazos (REJECT)       : {:.0f}".format(m["rejected"]))
    print("  --- MAC 802.11p ---")
    print("  Paquetes enviados       : {:.0f}".format(m["sent_pkts"]))
    print("  Paquetes recibidos      : {:.0f}".format(m["received"]))
    print("  Colisiones (SNIRLost)   : {:.0f}".format(m["snir_lost"]))
    print("  Perdidos total          : {:.0f}".format(m["total_lost"]))
    print("  --- Derivadas ---")
    print("  Overhead app (pkts/s)   : {:.3f}".format(m["overhead_pps"]))
    print("  PDR MAC (%)             : {:.1f}".format(m["pdr_mac"]))
    print("  PDR servicio CSReply/CSR: {:.1f}".format(m["service_pdr"]))


if __name__ == "__main__":
    main()
