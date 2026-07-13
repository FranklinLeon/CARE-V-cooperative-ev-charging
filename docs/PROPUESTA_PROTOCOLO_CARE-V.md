# CARE-V — Protocolo Cooperativo Adaptativo para Asistencia de Recarga de Vehículos Eléctricos en VANET

> *Cooperative Adaptive Recharge for Electric Vehicles*
> Escenario urbano de Cuenca, simulado en SUMO + Veins (OMNeT++ 6.3 / Veins 5.x).
> Construido sobre los módulos ya implementados: `BeaconList` (NNT), `EVChargingMsg`, `EVChargingApp`, `RSUChargingManager` y `slot_manager`.

---

## 1. Resumen ejecutivo

Sistema cooperativo **V2V/V2I** para asistencia de recarga de vehículos eléctricos (EV). Cuando un EV baja del 40 % de estado de carga (SoC), genera una **solicitud de asistencia** que se encamina **salto a salto (sin inundación)** hasta un RSU usando un criterio **greedy predictivo** (posición + rumbo + velocidad). El RSU conoce el estado completo de las estaciones de carga y devuelve una **recomendación de slot** que viaja **de regreso por la ruta inversa**, con **tolerancia al retardo (DTN)** y un **tiempo máximo de persistencia** cuando los enlaces se rompen.

Las dos contribuciones algorítmicas — donde está el "peso" del trabajo — son:

1. **Algoritmo de enrutamiento bidireccional (Alg. 1):** decisión de siguiente salto sin broadcast, ida (vehículo→RSU) con greedy predictivo, y vuelta (RSU→vehículo) con ruta inversa + DTN sobre posición predicha.
2. **Algoritmo de optimización de estaciones en el RSU (Alg. 2):** asignación de slot que conoce ocupación, cola, porcentaje de carga del ocupante actual y tiempo estimado hasta liberarse, con control de admisión y reserva con expiración.

---

## 2. Problema

Los EV necesitan información **actualizada** de estaciones de carga (qué slot, con qué cola, cuándo se libera). Por la movilidad y la conectividad intermitente:

- No siempre hay enlace directo EV↔RSU → se requiere **multi-salto cooperativo**.
- El **broadcast/flooding satura el canal** (medido: PDR cae a 1.6 % y overhead 61 pkt/s vs unicast). → el reenvío debe ser **dirigido**.
- Cuando el RSU responde, **el vehículo ya se movió** → el camino de vuelta es un problema distinto al de ida.
- Las estaciones **se llenan** (60 EV compitiendo por 6 slots) → hace falta **control de admisión** y datos finos de disponibilidad, no solo "libre/ocupado".

---

## 3. Arquitectura

| Elemento | Rol |
|---|---|
| **EV solicitante** | Detecta SoC bajo, emite la solicitud, recibe y confirma la recomendación. |
| **Vehículo retransmisor** | Reenvía solicitudes/recomendaciones de otros como siguiente salto. Puede actuar como *custodio DTN* (store-carry-forward). |
| **RSU** | **No es estación de carga.** Recopila estado de estaciones, ejecuta el Alg. 2, emite WSA y responde recomendaciones. Ancla geográfica conocida. |
| **Estación de carga** | Infraestructura física con *N* slots; reporta su estado al RSU (en simulación, vía el `slot_manager` / TraCI). |

**Supuestos** (acordados): los **IDs no cambian**; la **posición de los RSU es conocida**; el reloj está aproximadamente sincronizado (timestamp en cada mensaje).

---

## 4. Tipos de mensaje WAVE — separación correcta

Distinguimos el **contenedor WAVE** (BSM / WSA / WSM) del **sub-tipo de aplicación** que viaja dentro del WSM. Esto corrige la mezcla actual donde todo iba como un solo `EVChargingMsg`.

| Contenedor | Canal | Propósito | Difusión |
|---|---|---|---|
| **BSM** (Basic Safety Message) | CCH (178) | **Control de comunicación**: alimenta la tabla de vecinos (NNT). | Broadcast **1 salto** (local, NO se reenvía). |
| **WSA** (WAVE Service Advertisement) | CCH (178) | El **RSU anuncia el servicio** de asistencia de recarga (su ID, posición, canal SCH a usar). Da a los EV el ancla del RSU. | Broadcast 1 salto desde el RSU. |
| **WSM** (WAVE Short Message) | SCH (180) | **Payload de servicio**: solicitud, recomendación, ACK, estado de batería/posición. | **Unicast dirigido** salto a salto (Alg. 1). |

> **Aclaración sobre "no broadcast":** el broadcast de **1 salto** (BSM y WSA) es necesario y barato — es local. Lo que se prohíbe es el **flooding multi-salto** de la solicitud. El WSM de servicio siempre va **unicast al siguiente salto** elegido por el Alg. 1.

### 4.1 Formato BSM (control → NNT)
```
BSM {
  nodeId            // ID estable del emisor
  pos (x, y)        // posición actual
  speed             // módulo de velocidad
  heading           // rumbo (rad o vector unitario)
  role              // EV | RELAY | RSU
  socClass          // NORMAL | ASSIST | CRITICAL  (opcional, sin valor exacto)
  seqId             // contador de beacon
  timestamp
}
```
Reutiliza/extiende los campos NNT ya presentes en `TraCIDemo11pMessage.msg`.

### 4.2 Formato WSA (RSU → anuncio de servicio)
```
WSA {
  rsuId
  rsuPos (x, y)
  serviceId = "EV_CHARGING_ASSIST"
  schChannel = 180
  rsuLoadHint     // % global de saturación de estaciones (para decidir si vale la pena pedir)
  timestamp
}
```

### 4.3 Formato WSM (servicio, con sub-tipo)
```
WSM {
  appType    : HELP_REQUEST | CHARGING_RECOMMENDATION | ACK | REJECT
  srcId, srcPos0, srcSpeed0, srcHeading0, t0   // cinemática del solicitante al crear
  dstId                                        // destino del salto final (RSU en ida, EV en vuelta)
  soc                                          // estado de carga del EV
  priority   : LOW | HIGH(crítico)
  path[]     : [srcId, hop1, hop2, ...]        // breadcrumb (ruta inversa)
  ttlHops                                      // límite de saltos
  deadline   = t0 + T_persist                  // persistencia DTN (tiempo absoluto)
  payload    : { recomendación: stationId, slotId, etaSlot, waitEst }  // solo en RECOMMENDATION
}
```

Mapeo con lo existente: el enum actual `BSM/CSR/CSREPLY/CONFIRM/ROUTE/ARRIVAL/REJECT` se simplifica a `HELP_REQUEST (=CSR)`, `CHARGING_RECOMMENDATION (=CSREPLY)`, `ACK (=CONFIRM)`, `REJECT`. `ROUTE/ARRIVAL` pasan a ser eventos internos del EV, no mensajes de red.

---

## 5. Tabla de vecinos (NNT) — ya implementada, extendida

Cada nodo mantiene una `BeaconList` (NNT). Por cada vecino guarda:

| Campo | Origen | Uso |
|---|---|---|
| `nodeId` | BSM | identidad |
| `pos (x,y)` | BSM | progreso geográfico |
| `speed`, `heading` | BSM | **predicción de enlace (LET)** y posición futura |
| `socClass` | BSM | priorizar relays con batería sana |
| `timestamp` | BSM | expiración (`PurgeBeacons(T_exp)`) |
| `linkLifetime` | derivado | vida estimada del enlace (§7.1) |
| `progressToRSU` | derivado | cuánto acerca al RSU |

Además, una entrada especial **RSU-anchor** (id + posición), poblada por la WSA o por BSM con `role=RSU`. Ya existen `Search_RSU_NNT()` y `SearchBeaconRSU()` para esto.

---

## 6. Beaconing adaptativo

La frecuencia del BSM se adapta a velocidad y densidad para mantener la NNT fresca **sin congestionar** el canal.

```
T_beacon = clamp(T_min, T_max,  K / (speed + ε))

T_min = 0.2 s, T_max = 2.0 s, K ≈ 7.5,  ε pequeño
```

- **Centro histórico** (v ≈ 2–5 m/s): T ≈ 2 s (enlaces estables, no hace falta refrescar tanto).
- **Avenidas** (v ≈ 12–18 m/s): T ≈ 0.5 s (topología cambia rápido).
- **Control de congestión** (estilo ETSI DCC): si el canal está ocupado (CBR alto / `Nv = CounterBeacons()` elevado), se alarga T para evitar colapso.
- **Excepción crítica:** un EV en estado **CRITICAL** fuerza `T_min` para que sus vecinos lo rastreen y su solicitud se propague mejor.

---

## 7. Estados energéticos

| Estado | Condición | Acción |
|---|---|---|
| **NORMAL** | SoC > 40 % | Solo BSM; no solicita. |
| **ASSIST** | 15 % < SoC ≤ 40 % | Genera `HELP_REQUEST` (priority LOW). |
| **CRITICAL** | SoC ≤ 15 % | `HELP_REQUEST` priority HIGH: TTL/persistencia mayores, beacon a T_min, preferencia en el Alg. 2. |

Histéresis para no oscilar: una vez emitida la solicitud, no se reemite hasta que (a) llega recomendación+ACK, (b) vence `T_persist`, o (c) el SoC cruza otro umbral (ASSIST→CRITICAL).

---

## 8. Algoritmo 1 — Enrutamiento bidireccional sin broadcast

### 8.1 Métricas de soporte

**Vida del enlace (LET — Link Expiration Time).** Para el nodo propio *i* y un vecino *j*, con posiciones y velocidades relativas y rango de transmisión *r*:

```
a = vx_i − vx_j      c = x_i − x_j
b = vy_i − vy_j      d = y_i − y_j

LET = ( −(ac + bd) + sqrt( (a²+b²)·r² − (ad − bc)² ) ) / (a² + b²)
```

LET grande ⇒ el enlace durará más ⇒ relay más confiable.

**Progreso hacia el destino** (RSU en la ida, posición predicha del EV en la vuelta):

```
progress(j) = dist(self, D) − dist(j, D)        // positivo = nos acerca a D
```

**Alineación de rumbo** con la dirección hacia D:

```
align(j) = cos(ángulo entre heading_j y (D − pos_j))   ∈ [−1, 1]
```

### 8.2 Selección de siguiente salto (núcleo, ida y vuelta)

```
función ELEGIR_NEXT_HOP(D):           // D = destino objetivo (RSU o pos. predicha del EV)
    cand = { j ∈ NNT : progress(j) > 0 }          // solo vecinos que acercan a D
    si cand está vacío:
        return DTN                                 // store-carry-forward
    para cada j en cand:
        F(j) = w1·norm(progress(j)) + w2·norm(LET(j)) + w3·max(0, align(j))
               − w4·penal_soc(j)                    // evita relays con batería crítica
    return argmax_j F(j)
```

Pesos sugeridos: `w1=0.45` (progreso), `w2=0.30` (estabilidad del enlace), `w3=0.20` (rumbo), `w4=0.05`. **No hay broadcast:** se envía un único WSM unicast al `argmax`.

### 8.3 Ida: vehículo → RSU

```
EV genera HELP_REQUEST:
    rellena srcPos0/Speed0/Heading0/t0, soc, priority
    path = [srcId]
    deadline = t0 + T_persist(priority)
    D = RSU-anchor (de la NNT/WSA)

En cada nodo que tiene el WSM (incluido el origen):
    si RSU es vecino directo (Search_RSU_NNT):
        enviar WSM al RSU; fin
    nh = ELEGIR_NEXT_HOP(D = RSU.pos)
    si nh == DTN:
        almacenar WSM; reintentar al recibir el próximo BSM; descartar si now > deadline
    sino:
        path.append(self.id);  ttlHops--
        si ttlHops == 0: descartar (o pasar a DTN según priority)
        enviar WSM unicast a nh
```

### 8.4 Vuelta: RSU → vehículo (ruta inversa + DTN sobre posición predicha)

El RSU ya tiene `path = [src, r1, r2, ..., rk]`. Responde con `CHARGING_RECOMMENDATION` **intentando la ruta inversa**, y si se rompe, cae a greedy predictivo hacia **dónde estará el EV ahora**:

```
RSU construye CHARGING_RECOMMENDATION:
    copia path (para invertir), payload = {stationId, slotId, etaSlot, waitEst}
    deadline = now + T_persist(priority)

En cada nodo de la vuelta:
    si dstId (EV) es vecino directo: entregar; enviar ACK hacia RSU; fin
    nextRev = siguiente nodo en la ruta inversa (path.pop)
    si nextRev ∈ NNT (sigue siendo vecino):
        enviar WSM unicast a nextRev
    sino:                                   // la ruta inversa se rompió → predicción
        D_pred = srcPos0 + srcSpeed0 · (now − t0) · û(srcHeading0)   // (o sobre su ruta SUMO si se conoce)
        nh = ELEGIR_NEXT_HOP(D = D_pred)
        si nh == DTN: almacenar y reintentar hasta deadline
        sino: enviar unicast a nh
```

- **Predicción de posición del EV:** lineal con la cinemática registrada en la solicitud (`srcPos0, srcSpeed0, srcHeading0, t0`). Mejora opcional: proyectar sobre la ruta SUMO del EV si está disponible.
- **DTN / persistencia:** todo WSM lleva `deadline`. Un nodo *custodio* guarda el mensaje, lo reintenta en cada actualización de NNT y lo **descarta al vencer `T_persist`**. `T_persist(HIGH) > T_persist(LOW)` (p. ej. 30 s vs 12 s).
- **ACK:** al recibir la recomendación, el EV emite `ACK` de regreso al RSU (misma maquinaria) para confirmar la reserva; si el RSU no recibe ACK antes de `ETA + margen`, **libera la reserva** (§9.4).

### 8.5 Por qué supera al baseline
Frente a flooding (ya medido: PDR 1.6 %, overhead 61 pkt/s), el unicast dirigido predictivo mantiene **overhead bajo** y añade **resiliencia DTN** para los casos donde el unicast puro falla por movilidad — precisamente el escenario de la vuelta.

---

## 9. Algoritmo 2 — Optimización de estaciones en el RSU

Extiende el `C(i,j)` ya existente con **conocimiento fino de disponibilidad** y **control de admisión**.

### 9.1 Estado que conoce el RSU (por slot j)
```
state(j)         ∈ {FREE, RESERVED, OCCUPIED}
occupantSoC(j)   // SoC actual del que carga
targetSoC        // p.ej. 0.85
power(j)         // 22 kW
queue(s)         // EVs en cola en la estación s
```

### 9.2 Tiempo estimado hasta liberarse (ETF)
```
ETF(j) =  0                                             si FREE
          ETA del reservante                            si RESERVED
          (targetSoC − occupantSoC)·capacidad / power   si OCCUPIED   // % que falta cargar
```

Tiempo de espera del EV *i* en la estación *s*:
```
wait(i, s) = max( 0,  (Σ ETF de slots ocupados/reservados delante en cola) − ETA(i→s) )
```

### 9.3 Función de costo y asignación
```
C(i, j) = α·norm(ETA(i→s_j)) + β·norm(wait(i, s_j)) + γ·SoC_i + δ·balance(s_j)

α=0.40, β=0.30, γ=0.20, δ=0.10
norm(ETA)  = ETA / ETA_max          norm(wait) = wait / T_wait_max
balance(s) = ocupación(s)/capacidad(s)        // penaliza saturar una sola estación
```

- `γ·SoC_i`: menor SoC ⇒ menor costo ⇒ **mayor prioridad** (coherente con minimizar; mantiene el criterio actual).
- **Restricción de alcance:** solo se consideran estaciones que el EV **puede alcanzar con su SoC actual** (`dist(i→s) ≤ rango(SoC_i)`). Esto evita recomendar una estación inalcanzable — adición importante frente al modelo actual.
- Se asigna `argmin_j C(i,j)` entre slots **FREE** (o el de menor ETF si todos ocupados pero dentro de umbral).

### 9.4 Control de admisión y reserva con expiración
```
si no hay slot alcanzable, o min C(i,j) > C_umbral:
    si priority == CRITICAL:
        encolar y devolver mejor opción con waitEst (no rechazar a un crítico)
    sino:
        REJECT con sugerencia { estación menos cargada, waitEst }   // el EV puede reintentar (DTN)
sino:
    RESERVED(j) con expiración = ETA(i→s) + margen
    si el EV no llega (sin ARRIVAL/ACK) antes de la expiración → release(j)  // evita deadlock por no-show
```

Transiciones: `FREE → RESERVED` (al recomendar) → `OCCUPIED` (al llegar) → `FREE` (al alcanzar targetSoC o por expiración). Ya implementadas en `slot_manager`.

---

## 10. Métricas de evaluación

| Métrica | Definición | Por qué importa |
|---|---|---|
| **PDR** | solicitudes entregadas al RSU / generadas | confiabilidad de la ida |
| **Tasa de entrega de recomendación** | recomendaciones que llegan al EV / emitidas por RSU | confiabilidad de la **vuelta** (lo difícil) |
| **Retardo extremo a extremo** | t(recomendación recibida) − t(solicitud creada) | utilidad temporal |
| **Tiempo de recomendación** | t(RSU responde) − t(RSU recibe) | costo del Alg. 2 |
| **Número de saltos** | longitud de `path` | eficiencia del routing |
| **Overhead** | pkt de control + reenvíos por solicitud entregada | vs flooding (baseline ya medido) |
| **Tasa de éxito de solicitudes** | EV que obtienen slot / EV que lo pidieron | servicio efectivo |
| **DTN: ratio de entrega vía custodia** | mensajes salvados por store-carry-forward | aporte de la tolerancia al retardo |
| **DTN: tiempo de custodia medio** | tiempo que un WSM viaja "cargado" | latencia extra de DTN |
| **Balance de ocupación** | desviación estándar de ocupación entre estaciones | calidad del Alg. 2 |
| **Tasa de no-show / reservas expiradas** | reservas liberadas sin llegada | robustez del control de admisión |
| **Equidad / EV agotados** | EV que llegan a SoC=0 | impacto real en el usuario |

Comparativas: **CARE-V vs Flooding** (baseline existente) y **unicast simple vs unicast+DTN** (para aislar el aporte de la persistencia).

---

## 11. Escenario de simulación

- Mapa urbano tipo Cuenca: `veins/examples/reto_mapa_grande/` (~3 km × 3.7 km).
- 60 EV (30 %) + tráfico de fondo; 2 estaciones × 3 slots (22 kW); ≥1 RSU activo (`ChargingScenario.ned`).
- SoC inicial aleatorio (`set_random_batteries.py`); descarga nativa MMPEVEM.
- Sembrar conectividad intermitente (densidad variable) para que la **vuelta y el DTN** se ejerciten de verdad.

---

## 12. Plan de implementación (sobre el código existente)

| Pieza de diseño | Dónde se implementa | Acción |
|---|---|---|
| Separar BSM / WSA / WSM | `EVChargingMsg.msg` + nuevo campo contenedor | Refactor del enum a `appType` + tipo WAVE |
| NNT extendida (LET, progreso) | `beacon.{h,cc}` (`BeaconList`) | Añadir `linkLifetime`, helpers de predicción |
| Beaconing adaptativo | `EVChargingApp` / `TraCIDemo11p` (`handleSelfMsg`) | T_beacon en función de velocidad/densidad |
| Alg. 1 ida (greedy predictivo) | `EVChargingApp::onWSM` | `ELEGIR_NEXT_HOP` + unicast |
| Alg. 1 vuelta (ruta inversa + DTN) | `EVChargingApp` + buffer de custodia | breadcrumb `path`, predicción, `deadline` |
| WSA del RSU | `RSUChargingManager` | emitir anuncio de servicio |
| Alg. 2 (ETF, alcance, admisión, reserva-expira) | `slot_manager.py` + `RSUChargingManager.cc` | extender `C(i,j)` y estados |
| Métricas | `recordScalar` + `parse_results.py` / `compare_protocols.py` | añadir DTN y vuelta |

---

## 13. Riesgos y mitigaciones

| Riesgo | Mitigación |
|---|---|
| Ruta inversa se rompe casi siempre (alta movilidad) | Fallback a greedy predictivo + DTN ya previsto en §8.4. |
| DTN infla la latencia | `T_persist` acotado; medir tiempo de custodia; priorizar críticos. |
| Reservas "fantasma" (EV no llega) | Expiración de reserva + release (§9.4). |
| Predicción de posición pobre en curvas | Opción de proyectar sobre la ruta SUMO en vez de lineal. |
| Saturación (60 EV / 6 slots) | Control de admisión + sugerencia de estación menos cargada + equidad para críticos. |

---

## 14. Conclusiones esperadas

Se espera demostrar que la combinación de **(i)** beaconing adaptativo, **(ii)** enrutamiento unicast predictivo bidireccional y **(iii)** tolerancia al retardo con persistencia acotada, junto con un **(iv)** algoritmo de asignación de slot consciente de la disponibilidad real, mejora frente al flooding tanto la **confiabilidad de la entrega** (especialmente en el camino de vuelta RSU→EV) como la **eficiencia y equidad** en el uso de las estaciones de carga, con **overhead sustancialmente menor**.
