#!/usr/bin/env python3
"""
compare_carev.py — Fase 7: tabla comparativa de las 4 estrategias
=================================================================
Flooding / Unicast simple / CARE-V / CARE-V sin DTN (ablacion).
Lee los .sca de results_cmp/* (corridas de 400 s con la misma distribucion
de baterias) y produce la tabla del informe + comparativa_carev.png.

Reutiliza los extractores de parse_results.py y agrega los escalares CARE-V.
"""
import os

from parse_results import load_scalars, agg

SIM_TIME_S = 400.0

CONFIGS = [
    ("Flooding",        "results_cmp/flood"),
    ("Unicast simple",  "results_cmp/unicast"),
    ("CARE-V sin DTN",  "results_cmp/carev_nodtn"),
    ("CARE-V",          "results_cmp/carev"),
]


def metrics(result_dir):
    rows = load_scalars(result_dir)

    m = {}
    # --- Ida ---
    m["csr_sent"]     = agg(rows, "csrSent")
    m["csr_received"] = agg(rows, "csrReceived", "rsu")
    m["csr_relayed"]  = agg(rows, "csrRelayed") + agg(rows, "helpForwarded")
    m["pdr_ida"] = (m["csr_received"] / m["csr_sent"] * 100.0) if m["csr_sent"] else 0.0

    # --- Servicio (RSU) ---
    m["cs_reply"] = agg(rows, "csReplySent", "rsu")
    m["assigned"] = agg(rows, "assignedOk", "rsu")
    m["rejected"] = agg(rows, "rejected", "rsu")

    # --- Vuelta (la metrica clave de CARE-V) ---
    m["reply_delivered"] = agg(rows, "latencyCount")      # replies recibidas (1/EV)
    m["pdr_vuelta"] = (m["reply_delivered"] / m["cs_reply"] * 100.0) if m["cs_reply"] else 0.0
    m["ack_rsu"] = agg(rows, "ackReceived", "rsu")        # ciclo e2e confirmado
    lat_sum = agg(rows, "latencySum")
    m["latency_ms"] = (lat_sum / m["reply_delivered"] * 1000.0) if m["reply_delivered"] else 0.0

    # --- DTN ---
    m["custody_stored"]    = agg(rows, "custodyStored") + agg(rows, "rsuCustodyStored")
    m["custody_delivered"] = agg(rows, "custodyDelivered") + agg(rows, "rsuCustodyDelivered")
    ct = agg(rows, "custodyTimeSum")
    cd = agg(rows, "custodyDelivered")
    m["custody_time_s"] = (ct / cd) if cd else 0.0

    # --- Alg. 2 (solo CARE-V registra >0) ---
    m["arrivals"]  = agg(rows, "arrivals", "rsu")
    m["no_show"]   = agg(rows, "noShow", "rsu")
    m["queued"]    = agg(rows, "queuedCritical", "rsu")
    m["served_q"]  = agg(rows, "queueServed", "rsu")

    # --- Canal / overhead ---
    app_pkts = m["csr_sent"] + m["csr_relayed"] + m["cs_reply"] \
             + agg(rows, "recoRelayed") + agg(rows, "ackSent") + agg(rows, "arrivalSent")
    m["overhead_pps"] = app_pkts / SIM_TIME_S
    m["beacon_pps"] = agg(rows, "bsmSent") / SIM_TIME_S   # costo de la NNT (honesto)
    rcv  = agg(rows, "ReceivedBroadcasts") + agg(rows, "ReceivedUnicastPackets")
    lost = agg(rows, "TotalLostPackets")
    m["pdr_mac"] = (rcv / (rcv + lost) * 100.0) if (rcv + lost) else 0.0
    m["snir_lost"] = agg(rows, "SNIRLostPackets")

    return m


ROWS = [
    ("Solicitudes generadas",            "csr_sent",        "{:.0f}"),
    ("Solicitudes en RSU",               "csr_received",    "{:.0f}"),
    ("PDR ida (%)",                      "pdr_ida",         "{:.1f}"),
    ("Reenvios (relay/flood)",           "csr_relayed",     "{:.0f}"),
    ("Slots asignados",                  "assigned",        "{:.0f}"),
    ("Rechazos",                         "rejected",        "{:.0f}"),
    ("Recomendaciones ENTREGADAS",       "reply_delivered", "{:.0f}"),
    ("PDR vuelta (%)",                   "pdr_vuelta",      "{:.1f}"),
    ("ACK e2e en RSU",                   "ack_rsu",         "{:.0f}"),
    ("Latencia media (ms)",              "latency_ms",      "{:.1f}"),
    ("Custodias DTN (entregadas/total)", None,              None),   # especial
    ("Tiempo medio de custodia (s)",     "custody_time_s",  "{:.2f}"),
    ("ARRIVALs efectivos (OCCUPIED)",    "arrivals",        "{:.0f}"),
    ("No-shows",                         "no_show",         "{:.0f}"),
    ("Criticos encolados/servidos",      None,              None),   # especial
    ("Overhead app (pkt/s)",             "overhead_pps",    "{:.2f}"),
    ("Overhead beacons NNT (pkt/s)",     "beacon_pps",      "{:.2f}"),
    ("PDR MAC (%)",                      "pdr_mac",         "{:.1f}"),
    ("Colisiones (SNIRLost)",            "snir_lost",       "{:.0f}"),
]


def main():
    results = []
    for label, d in CONFIGS:
        if not os.path.isdir(d):
            print(f"[AVISO] falta {d} — corre run_comparison.sh primero")
            return
        results.append((label, metrics(d)))

    # ---- Tabla texto (informe) ----
    w0 = 34
    wc = 17
    header = "Metrica (400 s)".ljust(w0) + "".join(lbl.rjust(wc) for lbl, _ in results)
    sep = "-" * len(header)
    lines = [sep, header, sep]
    for name, key, fmt in ROWS:
        cells = []
        for _, m in results:
            if name.startswith("Custodias"):
                cells.append(f"{m['custody_delivered']:.0f}/{m['custody_stored']:.0f}")
            elif name.startswith("Criticos"):
                cells.append(f"{m['queued']:.0f}/{m['served_q']:.0f}")
            else:
                cells.append(fmt.format(m[key]))
        lines.append(name.ljust(w0) + "".join(c.rjust(wc) for c in cells))
    lines.append(sep)
    table = "\n".join(lines)
    print(table)
    with open("tabla_carev.txt", "w") as f:
        f.write(table + "\n")
    print("\n[OK] tabla_carev.txt")

    # ---- Grafica (4 subplots de barras) ----
    try:
        import matplotlib
        matplotlib.use("Agg")
        import matplotlib.pyplot as plt

        labels = [lbl for lbl, _ in results]
        colors = ["#c0392b", "#d38400", "#5a8bbf", "#00876c"]
        panels = [
            ("PDR de la vuelta (%)", [m["pdr_vuelta"] for _, m in results]),
            ("PDR de la ida (%)",    [m["pdr_ida"] for _, m in results]),
            ("Overhead app (pkt/s)", [m["overhead_pps"] for _, m in results]),
            ("Ciclos completos (ACK e2e)", [m["ack_rsu"] for _, m in results]),
        ]
        fig, axes = plt.subplots(2, 2, figsize=(11, 7))
        fig.suptitle("CARE-V vs baselines — escenario urbano, 400 s, misma semilla", fontsize=13)
        for ax, (title, vals) in zip(axes.flat, panels):
            bars = ax.bar(labels, vals, color=colors)
            ax.set_title(title, fontsize=11)
            ax.tick_params(axis="x", labelsize=8)
            for b, v in zip(bars, vals):
                ax.text(b.get_x() + b.get_width() / 2, v, f"{v:.1f}",
                        ha="center", va="bottom", fontsize=9)
        plt.tight_layout()
        plt.savefig("comparativa_carev.png", dpi=140)
        print("[OK] comparativa_carev.png")
    except Exception as e:
        print(f"[AVISO] grafica no generada: {e}")


if __name__ == "__main__":
    main()
