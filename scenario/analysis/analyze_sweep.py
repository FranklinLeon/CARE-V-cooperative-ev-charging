#!/usr/bin/env python3
"""
analyze_sweep.py — Analisis de sensibilidad de los pesos de F(j)
================================================================
Lee results_sweep/<tag>_s<seed>/*.sca, agrupa por tag, promedia sobre semillas
(media +/- desviacion) y produce:
  - tabla_sensibilidad.txt   (para el informe)
  - sensibilidad_pesos.png   (PDR ida y latencia por variante)

Metricas por variante:
  PDR ida (%)   = CSR que llegan al RSU / CSR generados   (metrica principal)
  Latencia (ms) = latencySum / replies                    (calidad de la vuelta)
  Asignados / Rechazos / ARRIVALs / No-shows              (efecto en el servicio)

Uso:  python3 analyze_sweep.py            (lee results_sweep/)
      python3 analyze_sweep.py otro_dir
"""
import os
import sys
import glob
import math
import re

from parse_results import load_scalars, agg


def metrics(result_dir):
    rows = load_scalars(result_dir)
    csr_sent = agg(rows, "csrSent")
    csr_recv = agg(rows, "csrReceived", "rsu")
    replies  = agg(rows, "latencyCount")
    lat_sum  = agg(rows, "latencySum")
    return {
        "pdr_ida":  (csr_recv / csr_sent * 100.0) if csr_sent else 0.0,
        "latency":  (lat_sum / replies * 1000.0) if replies else 0.0,
        "assigned": agg(rows, "assignedOk", "rsu"),
        "rejected": agg(rows, "rejected", "rsu"),
        "arrivals": agg(rows, "arrivals", "rsu"),
        "no_show":  agg(rows, "noShow", "rsu"),
    }


def mean_std(xs):
    if not xs:
        return 0.0, 0.0
    m = sum(xs) / len(xs)
    if len(xs) < 2:
        return m, 0.0
    var = sum((x - m) ** 2 for x in xs) / (len(xs) - 1)
    return m, math.sqrt(var)


def main():
    root = sys.argv[1] if len(sys.argv) > 1 else "results_sweep"
    if not os.path.isdir(root):
        print(f"[ERROR] no existe {root} — corre run_weight_sweep.sh primero")
        return

    # Agrupar subdirectorios <tag>_s<seed> por tag, preservando el orden de aparicion
    groups = {}
    order = []
    for d in sorted(glob.glob(os.path.join(root, "*_s*"))):
        if not os.path.isdir(d):
            continue
        tag = re.sub(r"_s\d+$", "", os.path.basename(d))
        if tag not in groups:
            groups[tag] = []
            order.append(tag)
        groups[tag].append(d)

    if not order:
        print(f"[ERROR] no hay subdirectorios <tag>_s<seed> en {root}")
        return

    keys = [("pdr_ida", "PDR ida %", "{:.1f}"),
            ("latency", "Latencia ms", "{:.0f}"),
            ("assigned", "Asign.", "{:.0f}"),
            ("rejected", "Rechazos", "{:.0f}"),
            ("arrivals", "ARRIVALs", "{:.0f}"),
            ("no_show", "No-show", "{:.0f}")]

    agr = {}     # tag -> {key: (mean, std)}
    nseeds = {}
    for tag in order:
        per = [metrics(d) for d in groups[tag]]
        nseeds[tag] = len(per)
        agr[tag] = {k: mean_std([p[k] for p in per]) for k, _, _ in keys}

    # ---- Tabla texto ----
    w0 = 12
    header = "Variante".ljust(w0) + "".join(lbl.rjust(16) for _, lbl, _ in keys)
    sep = "-" * len(header)
    lines = [f"Analisis de sensibilidad F(j)  (n={nseeds[order[0]]} semilla(s))",
             sep, header, sep]
    for tag in order:
        cells = []
        for k, _, fmt in keys:
            m, s = agr[tag][k]
            cells.append((fmt.format(m) + ("+-" + fmt.format(s) if s else "")).rjust(16))
        lines.append(tag.ljust(w0) + "".join(cells))
    lines.append(sep)
    # Delta vs base
    if "base" in agr:
        b = agr["base"]["pdr_ida"][0]
        lines.append(f"(PDR ida del punto de diseno 'base' = {b:.1f} %; "
                     "las variantes muestran robustez del entorno)")
    table = "\n".join(lines)
    print(table)
    with open("tabla_sensibilidad.txt", "w") as f:
        f.write(table + "\n")
    print("\n[OK] tabla_sensibilidad.txt")

    # ---- Grafica ----
    try:
        import matplotlib
        matplotlib.use("Agg")
        import matplotlib.pyplot as plt

        tags = order
        pdr  = [agr[t]["pdr_ida"][0] for t in tags]
        pdr_e = [agr[t]["pdr_ida"][1] for t in tags]
        lat  = [agr[t]["latency"][0] for t in tags]
        lat_e = [agr[t]["latency"][1] for t in tags]

        fig, (ax1, ax2) = plt.subplots(1, 2, figsize=(13, 5))
        fig.suptitle("Sensibilidad de los pesos de F(j) — CARE-V", fontsize=13)
        cols = ["#00876c" if t == "base" else "#5a8bbf" for t in tags]
        ax1.bar(tags, pdr, yerr=pdr_e, color=cols, capsize=3)
        ax1.set_title("PDR de la ida (%)"); ax1.set_ylim(0, 100)
        ax1.tick_params(axis="x", labelrotation=45, labelsize=8)
        ax2.bar(tags, lat, yerr=lat_e, color=cols, capsize=3)
        ax2.set_title("Latencia media (ms)")
        ax2.tick_params(axis="x", labelrotation=45, labelsize=8)
        plt.tight_layout()
        plt.savefig("sensibilidad_pesos.png", dpi=140)
        print("[OK] sensibilidad_pesos.png")
    except Exception as e:
        print(f"[AVISO] grafica no generada: {e}")


if __name__ == "__main__":
    main()
