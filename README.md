# CARE-V — Cooperative Adaptive Recharge for Electric Vehicles

Protocolo cooperativo **V2V/V2I** de asistencia de recarga para vehículos eléctricos (EV) en redes vehiculares (VANET), implementado sobre **Veins / OMNeT++ / SUMO**. Un EV con batería baja emite una solicitud que se encamina **salto a salto, sin inundación**, hasta una unidad de infraestructura (RSU); la RSU asigna la estación y el slot óptimos y la respuesta regresa por la red con **tolerancia al retardo (DTN)**.

![OMNeT++](https://img.shields.io/badge/OMNeT%2B%2B-6.3-0b5394)
![Veins](https://img.shields.io/badge/Veins-5.x-1f6feb)
![SUMO](https://img.shields.io/badge/SUMO-traffic%20sim-2e8b57)
![C++](https://img.shields.io/badge/C%2B%2B-11-00599c)
![Python](https://img.shields.io/badge/Python-3-3776ab)
![Docker](https://img.shields.io/badge/Docker-reproducible-2496ed)
![License](https://img.shields.io/badge/code-GPLv2-orange)

---

## Descripción

Los vehículos eléctricos necesitan información **actualizada** de las estaciones de carga (qué slot está libre, con qué cola y cuándo se liberará). La movilidad y la conectividad intermitente lo dificultan: no siempre hay enlace directo EV↔RSU, el *flooding* satura el canal, y cuando la RSU responde el vehículo ya se ha movido. **CARE-V** resuelve estos tres retos con enrutamiento unicast dirigido predictivo, un algoritmo de asignación de slot consciente de la disponibilidad real, y persistencia DTN acotada.

El trabajo se articula en **dos contribuciones algorítmicas**:

- **Algoritmo 1 — Enrutamiento bidireccional *greedy*-predictivo con DTN.** Cada nodo elige un único siguiente salto maximizando `F(j) = 0.45·progreso + 0.30·LET + 0.20·alineación − 0.05·penalSoC`. Si no hay vecino útil, custodia el mensaje (*store-carry-forward*) hasta un TTL. La vuelta usa ruta inversa → predicción de posición → DTN.
- **Algoritmo 2 — Asignación de slot en la RSU.** Minimiza `C(i,j) = 0.40·dist + 0.30·ETF + 0.20·SoC + 0.10·balance`, con restricción de alcance, reservas con expiración (anti *no-show*) y cola de críticos.

## Características

- Enrutamiento geográfico *greedy* con predicción de movilidad (LET, progreso, alineación de rumbo).
- Camino de vuelta robusto en cuatro mecanismos en cascada: entrega directa → ruta inversa → predicción → custodia DTN.
- *Beaconing* adaptativo `T = clamp(0.2 s, 2 s, K/(v+ε))` con freno de congestión y excepción para nodos críticos.
- Asignación de slot con tiempo estimado hasta liberarse (ETF), balance entre estaciones y control de admisión.
- Comparativa reproducible frente a *flooding* y unicast multi-salto, y análisis de sensibilidad de pesos sobre múltiples semillas.
- Ejecución **determinista** y **reproducible byte a byte** entre GUI y modo *headless*.

## Arquitectura

```mermaid
flowchart LR
    EV["EV solicitante<br/>SoC bajo"] -->|HELP_REQUEST| R1["Vehículo relay<br/>(F(j) / custodia DTN)"]
    R1 -->|unicast salto a salto| RSU["RSU<br/>Algoritmo 2"]
    RSU -->|CSReply: estación + slot| R2["Ruta inversa /<br/>predicción / DTN"]
    R2 -->|recomendación| EV
    RSU --- CS1["Estación CS1<br/>3 slots"]
    RSU --- CS2["Estación CS2<br/>3 slots"]
    EV -.->|ACK e2e| RSU
    EV ==>|conduce y carga| CS2
```

## Componentes y canales

| Componente | Rol | Canal / Puerto |
|---|---|---|
| `EVChargingApp` | Aplicación del EV: solicita, reenvía, confirma | WAVE CCH 178 / SCH 180 |
| `RSUChargingManager` | Gestor de slots y asignación (Alg. 2) | WAVE CCH 178 |
| `BeaconList` (NNT) | Tabla de vecinos con cinemática | — |
| TraCI (OMNeT++ ↔ SUMO) | Acople red–tráfico | TCP `9999` |
| Imagen Docker `oppveinsumo` | Entorno reproducible | — |

## Interfaz del protocolo (tipos de mensaje)

| Mensaje | Contenedor WAVE | Propósito |
|---|---|---|
| BSM | CCH, broadcast 1 salto | Alimenta la tabla de vecinos (NNT) |
| WSA | CCH, broadcast 1 salto | La RSU anuncia el servicio (ancla) |
| `HELP_REQUEST` (CSR) | WSM unicast | Solicitud de asistencia del EV |
| `CSReply` | WSM unicast | Recomendación de estación + slot |
| `REJECT` | WSM unicast | Rechazo con sugerencia y espera estimada |
| `ACK` / `ARRIVAL` | WSM unicast | Confirmación extremo a extremo y llegada |

## Modelo de datos

`EVChargingMsg` (mensaje del protocolo) transporta, entre otros campos:

| Campo | Uso |
|---|---|
| `msgType`, `senderId`, `targetId` | Tipo y direccionamiento |
| `posX/Y`, `speed`, `heading`, `soc` | Cinemática y estado de carga |
| `srcX0/Y0`, `srcSpeed0`, `srcHeading0`, `t0` | Base de la predicción de la vuelta |
| `path[]` | Breadcrumb (ruta inversa, anti-bucle) |
| `ttl`, `deadline` | Límite de saltos y persistencia DTN |
| `stationId`, `slotId`, `cost`, `waitEst` | Recomendación de la RSU |

## Resultados

Escenario urbano (~3×3.7 km, 199 vehículos, 60 EV, 1 RSU, 2 estaciones × 3 slots, 400 s).

| Métrica | Flooding | Unicast | CARE-V sin DTN | **CARE-V** |
|---|---:|---:|---:|---:|
| PDR de ida (%) | 73.1 | 76.8 | 48.0 | **97.7** |
| PDR de vuelta (%) | 66.7 | 100 | 100 | **100** |
| Overhead app (pkt/s) | 5.74 | 0.33 | 0.65 | **0.75** |

- La ablación aísla en **~50 puntos** el aporte del DTN (97.7 % → 48.0 % sin custodia).
- El análisis de sensibilidad (11 variantes × 5 semillas) muestra **robustez** de los pesos: el PDR permanece en `[92.5, 95.3] %`.

![Comparativa de estrategias](docs/figures/comparativa_carev.png)
![Latencia vs tiempo](docs/figures/latencia_vs_tiempo.png)
![Sensibilidad de pesos](docs/figures/sensibilidad_pesos.png)

El informe completo (IEEE) está en [`docs/informe_CARE-V.tex`](docs/informe_CARE-V.tex) y el detalle de resultados en [`docs/RESULTADOS_CAREV.md`](docs/RESULTADOS_CAREV.md).

## Instalación y ejecución

> Requisitos: OMNeT++ 6.3, Veins 5.x y SUMO 1.12 (o la imagen Docker `oppveinsumo` que empaqueta las tres).

1. **Ubicar los módulos** dentro de un árbol de Veins:
   - `src/traci/*` → `veins/src/veins/modules/application/traci/`
   - `scenario/*` → `veins/examples/reto_mapa_grande/`
2. **Compilar** (regenera el mensaje y `libveins`):
   ```bash
   docker run --rm -v "C:/vanet:/root/vanet" oppveinsumo bash scripts/build_carev.sh
   ```
3. **Ejecutar** una configuración desde `scenario/omnetpp.ini`:
   | Config | Propósito |
   |---|---|
   | `CAREV` | Protocolo completo (tabla de resultados) |
   | `CAREVnoDTN` | Ablación sin custodia DTN |
   | `Flooding` / `UnicastMultihop` | *Baselines* |
   | `CAREVProto` | Modo demostración con desglose de `F(j)` y `C(i,j)` |

## Reproducir los resultados

```bash
# Comparativa de las 4 estrategias -> tabla + comparativa_carev.png
docker run --rm -v "C:/vanet:/root/vanet" oppveinsumo bash scripts/run_comparison.sh

# Análisis de sensibilidad de pesos (5 semillas) -> tabla_sensibilidad + PNG
docker run --rm -v "C:/vanet:/root/vanet" oppveinsumo bash scripts/run_weight_sweep.sh 400 "0 1 2 3 4"

# Verificación de reproducibilidad GUI == headless
docker run --rm -v "C:/vanet:/root/vanet" oppveinsumo bash scripts/verify_headless.sh 22
```

## Confiabilidad de la comunicación

CARE-V emplea **unicast dirigido confiable**: el reenvío por salto usa los ACK de la capa MAC 802.11p (`useAcks`) sobre un canal único, porque se midió que el unicast sin ACK pierde ~5/6 de las tramas en zonas congestionadas. La persistencia DTN acotada (`deadline`) rescata los mensajes cuando los enlaces se rompen, y las reservas con expiración evitan bloqueos por *no-show*.

## Estructura del repositorio

```
├── src/traci/        Módulos CARE-V (C++/NED/msg): EVChargingApp, RSUChargingManager, beacon
├── scenario/         Escenario OMNeT++ (ChargingScenario.ned, omnetpp.ini) + SUMO + análisis
├── scripts/          Automatización con Docker (build, comparativas, sensibilidad, tests)
└── docs/             Informe IEEE, propuesta, resultados, guía de verificación y figuras
```

## Licencia

Proyecto de doble licencia (ver [`LICENSE`](LICENSE)):

- **Código** (`src/`, `scenario/`, `scripts/`): **GPLv2**, por derivar del framework Veins.
- **Documentación e informe** (`docs/`, `README`): © 2026 Franklin León Guanoquiza, **todos los derechos reservados** (uso para evaluación; sin copia ni obras derivadas sin permiso).

## Autor

**Franklin Josue León Guanoquiza** — Telecomunicaciones, Universidad de Cuenca.
Contacto: leonfranklin13@gmail.com
