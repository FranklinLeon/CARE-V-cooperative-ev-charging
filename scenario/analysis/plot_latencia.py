#!/usr/bin/env python3
"""
plot_latencia.py — Latencia extremo-a-extremo vs tiempo de simulacion.
Prueba la hipotesis: a medida que se inyectan mas autos (mejor conectividad),
la latencia de las solicitudes deberia BAJAR.

Lee las lineas 'LAT-SAMPLE t=.. lat_ms=.. hops=.. nnt=..' del log de una corrida
CARE-V y produce: tabla por ventanas de tiempo + latencia_vs_tiempo.png.

Uso:  python3 plot_latencia.py /root/vanet/logs/latencia.log
"""
import sys
import re

LOG = sys.argv[1] if len(sys.argv) > 1 else "/root/vanet/logs/latencia.log"

pat = re.compile(r"LAT-SAMPLE t=([\d.]+) ev=(\d+) hops=(\d+) lat_ms=([\d.]+) nnt=(\d+)")
samples = []
with open(LOG) as f:
    for line in f:
        m = pat.search(line)
        if m:
            samples.append((float(m.group(1)), int(m.group(3)),
                            float(m.group(4)), int(m.group(5))))

if not samples:
    print("Sin muestras LAT-SAMPLE en", LOG)
    sys.exit(0)

samples.sort()
print(f"=== {len(samples)} entregas medidas ===\n")
print(f"{'t_llegada':>10} {'hops':>5} {'latencia_ms':>12} {'vecinos_NNT':>12}")
for t, h, lat, nnt in samples:
    print(f"{t:>10.1f} {h:>5} {lat:>12.1f} {nnt:>12}")

# Promedio por ventanas de 50 s (para ver la tendencia)
print("\n=== Promedio por ventana de 50 s ===")
print(f"{'ventana':>14} {'n':>4} {'lat_media_ms':>14} {'nnt_medio':>10}")
buckets = {}
for t, h, lat, nnt in samples:
    b = int(t // 50) * 50
    buckets.setdefault(b, []).append((lat, nnt))
for b in sorted(buckets):
    xs = buckets[b]
    lat_avg = sum(v[0] for v in xs) / len(xs)
    nnt_avg = sum(v[1] for v in xs) / len(xs)
    print(f"{b:>6}-{b+50:<7} {len(xs):>4} {lat_avg:>14.1f} {nnt_avg:>10.1f}")

# Grafica
try:
    import matplotlib
    matplotlib.use("Agg")
    import matplotlib.pyplot as plt

    ts = [s[0] for s in samples]
    lats = [s[2] for s in samples]
    nnts = [s[3] for s in samples]

    fig, ax1 = plt.subplots(figsize=(10, 5))
    ax1.scatter(ts, lats, c="#c0392b", s=30, label="latencia por entrega")
    ax1.set_xlabel("tiempo de simulacion (s)")
    ax1.set_ylabel("latencia extremo-a-extremo (ms)", color="#c0392b")
    ax1.tick_params(axis="y", labelcolor="#c0392b")
    ax1.set_title("CARE-V: latencia vs tiempo (la conectividad mejora al llenarse el mapa)")

    ax2 = ax1.twinx()
    ax2.plot(ts, nnts, c="#00876c", marker=".", linewidth=1, label="vecinos en NNT")
    ax2.set_ylabel("vecinos en la NNT del solicitante", color="#00876c")
    ax2.tick_params(axis="y", labelcolor="#00876c")

    fig.tight_layout()
    plt.savefig("latencia_vs_tiempo.png", dpi=140)
    print("\n[OK] latencia_vs_tiempo.png")
except Exception as e:
    print(f"\n[AVISO] grafica no generada: {e}")
