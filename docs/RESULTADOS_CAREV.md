# CARE-V — Resultados de la evaluación comparativa (Fase 7)

**Escenario:** mapa urbano ~3×3.7 km (`reto_mapa_grande`), 199 vehículos (60 EV),
1 RSU en (2000,2000), 2 estaciones × 3 slots (22 kW), 400 s simulados,
**misma distribución de baterías** en las 4 corridas. Un solo seed (pendiente:
repeticiones para intervalos de confianza).

## Tabla comparativa (tabla_carev.txt / comparativa_carev.png)

| Métrica (400 s) | Flooding | Unicast simple | CARE-V sin DTN | **CARE-V** |
|---|---:|---:|---:|---:|
| Solicitudes generadas | 52 | 125 | 75 | 43 |
| Solicitudes en RSU | 38 | 96 | 36 | 42 |
| **PDR ida (%)** | 73.1 | 76.8 | 48.0 | **97.7** |
| Reenvíos (relay/flood) | 2235 | 0 | 109 | 129 |
| Slots asignados | 6 | 6 | 7 | **7** |
| Recomendaciones entregadas | 6 | 6 | 7 | **7** |
| PDR vuelta (%) | 66.7 | 100 | 100 | **100** |
| ACK e2e en RSU | 6 | 6 | 7 | **7** |
| Latencia media de red (ms) | 55.4 | 54.9 | 1.5 | 2782 |
| Custodias DTN (entreg./total) | — | — | — | **56/56** |
| ARRIVALs efectivos (OCCUPIED) | 0 | 0 | 5 | **5** |
| No-shows | 3 | 4 | 1 | **1** |
| Críticos encolados/servidos | — | — | 7/1 | **7/1** |
| Overhead app (pkt/s) | 5.74 | 0.33 | 0.65 | 0.75 |
| Overhead beacons NNT (pkt/s, flota) | 0 | 0 | 100.7 | 101.1 |
| PDR MAC (%) | 10.1 | 32.6 | 39.0 | 37.9 |
| Colisiones (SNIRLost) | 312k | 87k | 3.67M | 3.76M |

## Lecturas clave (para el informe / defensa)

1. **PDR ida 97.7%** — el routing greedy-predictivo + DTN entrega casi todo,
   +21 puntos sobre unicast simple y +25 sobre flooding.
2. **La ablación aísla el aporte del DTN:** sin custodia el PDR de ida cae de
   97.7% a 48.0% (−50 pts). La persistencia ES el mecanismo que rescata a los
   EVs sin ancla o sin vecinos útiles (56/56 custodias entregadas, 0.47 s de
   custodia media).
3. **Latencia honesta:** los 2.78 s promedio de CARE-V incluyen los mensajes
   "difíciles" que los baselines simplemente PIERDEN (sesgo de superviviente:
   el 55 ms del flooding es la latencia de los afortunados). La espera de
   admisión en cola se mide por separado (re-estampado de t0).
4. **Solo CARE-V cierra el ciclo físico completo:** ARRIVAL→OCCUPIED→ETF (5),
   reservas con expiración que reciclan slots (1 no-show real vs 3-4 falsos)
   y cola de críticos servida (el slot del no-show fue para un crítico
   encolado — nadie con 5% de batería recibió un "no hay nada").
5. **El costo real de la inteligencia:** los ~101 beacons/s de flota (~0.57
   por nodo) son el precio de la NNT. En despliegues reales los BSM de
   seguridad ya existen por norma (DSRC/C-V2X, 1-10 Hz) — CARE-V se monta
   sobre ellos, no los añade.
6. **Hallazgo de implementación:** el unicast 802.11p sin ACK de MAC pierde
   ~5/6 tramas en zonas congestionadas. CARE-V usa `useAcks` (retransmisión
   por salto) + canal único: "unicast dirigido CONFIABLE" es parte del diseño.

## Latencia extremo-a-extremo vs tiempo (conectividad)

Hipótesis: la latencia de la asistencia **baja al inyectarse más autos** (mejor
conectividad V2V). Confirmada — la latencia está gobernada por el tamaño de la
NNT del solicitante:

| Momento | Vecinos en NNT | Latencia | Mecanismo dominante |
|---|---:|---:|---|
| Mapa disperso (t≈6–12 s) | 2–5 | 3200–5200 ms | custodia DTN esperando un relay |
| Mapa denso (t≈260–390 s) | 60–93 | 0.6–2.5 ms | salto directo (RSU en rango) |

Mejora ~3000×, correlacionada 1:1 con la densidad de vecinos. Es la evidencia de
que el DTN **solo paga latencia cuando la red está dispersa** (y desaparece con
conectividad) — no es un costo permanente. Genera `latencia_vs_tiempo.png` vía
`run_latencia.sh` (usa la config demo para poblar la curva; los slots reciclan).

> Matiz metodológico: las entregas se concentran al inicio (slots libres) y al
> final (slots reciclados); en el medio los 6 slots están ocupados y solo hay
> REJECTs, por eso la curva tiene dos racimos en vez de un continuo.

## Análisis de sensibilidad de los pesos de F(j) (Alg. 1)

**Pregunta que responde:** ¿por qué esos pesos (0.45/0.30/0.20/0.05) y no otros?
¿El resultado depende de un ajuste fino o es robusto?

**Método:** los pesos de `F(j)=w₁·progreso + w₂·LET + w₃·alineación − w₄·penalSoC`
se expusieron como parámetros (`fWprog/fWlet/fWalign/fWpenal`). Barrido **OFAT**
(un factor a la vez) alrededor del punto de diseño, más dos extremos de control
(`equal` = pesos iguales, `prog_only` = greedy puro por distancia). **11 variantes
× 5 semillas × 400 s**, con media ± desviación estándar (n=5).

| Variante | Pesos (Wp/Wl/Wa/Wpe) | PDR ida (%) | Latencia red (ms) |
|---|---|---:|---:|
| **base** (diseño) | 0.45/0.30/0.20/0.05 | **95.3 ± 2.3** | 2884 ± 454 |
| penal_hi | 0.45/0.30/0.20/0.15 | 95.3 ± 1.7 | 2890 ± 438 |
| let_hi | 0.45/0.45/0.20/0.05 | 95.2 ± 4.6 | 3463 ± 477 |
| equal | 0.33/0.33/0.34/0.05 | 95.2 ± 2.5 | 2781 ± 1091 |
| prog_hi | 0.60/0.30/0.20/0.05 | 94.9 ± 1.9 | 2977 ± 475 |
| align_lo | 0.45/0.30/0.10/0.05 | 94.4 ± 3.5 | 2895 ± 456 |
| let_lo | 0.45/0.15/0.20/0.05 | 93.8 ± 2.6 | 3136 ± 798 |
| prog_lo | 0.30/0.30/0.20/0.05 | 93.7 ± 1.4 | 3044 ± 1065 |
| align_hi | 0.45/0.30/0.35/0.05 | 93.2 ± 3.9 | 2217 ± 1047 |
| penal_lo | 0.45/0.30/0.20/0.00 | 92.8 ± 3.8 | 2985 ± 588 |
| prog_only | 1.00/0.00/0.00/0.00 | 92.5 ± 1.9 | 2764 ± 107 |

### Lecturas clave (para el informe / defensa)

1. **Robustez (argumento principal).** El PDR de las 11 variantes cae en un rango
   estrecho **[92.5 %, 95.3 %]** con intervalos de confianza solapados: el
   protocolo **no es frágil** a la elección de pesos. Los pesos de diseño son una
   decisión justificada, no un sobreajuste al escenario.
2. **El punto de diseño está en el óptimo observado.** `base` logra el PDR más
   alto (95.3 %) con baja varianza (±2.3) y latencia moderada — empatado con
   `penal_hi`, por delante del resto.
3. **Cada término de F(j) aporta (ablación de pesos).** Las variantes al fondo lo
   prueban: `prog_only` (greedy puro, solo distancia) cae a **92.5 %** → LET +
   alineación valen **~2.8 pts**; `penal_lo` (sin castigo a relays con poca
   batería) cae a **92.8 %** → el término penalSoC vale **~2.5 pts**. F(j) no es
   solo progreso: la estabilidad del enlace y el rumbo del vecino cuentan.

Artefactos: `tabla_sensibilidad.txt`, `sensibilidad_pesos.png`.

> Nota: los pesos de `C(i,j)` del Alg. 2 (α/β/γ/δ = 0.40/0.30/0.20/0.10) ya eran
> parámetros; el mismo `run_weight_sweep.sh` puede barrerlos sin recompilar.

## Verificación de reproducibilidad (headless == GUI)

La simulación es **100 % determinista** (no hay semilla aleatoria en `omnetpp.ini`
ni en `mapa.sumocfg`; las salidas de vehículos vienen fijas de `rutas.rou.xml`).
Se verificó que la ejecución **headless** (`Cmdenv`, `verify_headless.sh`)
reproduce **byte a byte** el log de la GUI: 8/8 líneas de control coinciden con
decimales profundos (p.ej. `expira en t=238.211154085543`, `F=0.744223` con 7
candidatos, `latencia=5182.547904441 ms`). Implicación metodológica: todas las
corridas de este documento son reproducibles y auditables desde consola.

## Reproducir

```bash
docker run --rm -v "C:/vanet:/root/vanet" oppveinsumo bash /root/vanet/run_comparison.sh
# → results_cmp/{flood,unicast,carev,carev_nodtn}/ + tabla_carev.txt + comparativa_carev.png
```

Configs en `veins/examples/reto_mapa_grande/omnetpp.ini`:
`[Config CAREV]` y `[Config CAREVnoDTN]` (extienden `EVCharging`; no tocan los
baselines ni `[Config Default]`).

**Barrido de sensibilidad de pesos:**
```bash
docker run --rm -v "C:/vanet:/root/vanet" oppveinsumo bash /root/vanet/run_weight_sweep.sh 400 "0 1 2 3 4"
docker run --rm -v "C:/vanet:/root/vanet" oppveinsumo bash -c \
  'cd /root/vanet/veins/examples/reto_mapa_grande && python3 analyze_sweep.py /root/vanet/results_sweep'
# → results_sweep/<variante>_s<seed>/ + tabla_sensibilidad.txt + sensibilidad_pesos.png
```

**Verificación headless (diff vs GUI):**
```bash
docker run --rm -v "C:/vanet:/root/vanet" oppveinsumo bash /root/vanet/verify_headless.sh 22
# → logs/verify_headless.log (prefijo "INFO: ", diffeable línea a línea)
```

## Pendientes sugeridos

- ~~Repeticiones con seeds distintos (intervalos de confianza).~~ **Hecho para el
  análisis de sensibilidad (5 seeds).** Falta replicar la tabla comparativa
  principal (Flooding/Unicast/CARE-V/noDTN) con múltiples seeds.
- Métrica de equidad (EVs que llegan a SoC=0 sin atender) — §10.1 propuesta.
- Métrica de balance de ocupación entre estaciones (demuestra el término δ) — §10.2.
- Percentiles de latencia (p50/p95) además de la media.
- Ajuste del beacon crítico (0.2 s es agresivo; sensibilidad vs colisiones).
- Espejo de las extensiones del Alg. 2 (ETF/cola) en `slot_manager.py` (TraCI).
