# Guía de verificación CARE-V — de inicio a fin (GUI + logs)

> Objetivo: que puedas comprobar **tú mismo** cada afirmación de
> `DOCUMENTACION_CAREV.md` y `RESULTADOS_CAREV.md`, sin depender de nadie.
> Tiempo estimado: ~15 min la ruta rápida, ~45 min la completa con GUI.

---

## 0. Preparación (una sola vez por sesión)

1. **Docker Desktop** abierto (espera a que el ícono deje de "cargar").
   Comprobar: `docker info` en PowerShell no debe dar error.
2. **Para la GUI**: abrir **XLaunch/VcXsrv** con:
   - Multiple windows → Display number 0 → Start no client →
   - ✅ **Disable access control** (imprescindible).
3. Todos los comandos de abajo se pegan en **PowerShell** tal cual.

---

## 1. RUTA RÁPIDA (15 min, sin GUI): los tests por fase

Cada script recompila nada, corre una simulación corta y te imprime
exactamente la evidencia. Correr uno por uno y comparar con lo esperado.

### 1.1 ¿Compila todo desde cero?
```powershell
docker run --rm -v "C:/vanet:/root/vanet" oppveinsumo bash /root/vanet/build_carev.sh
```
**Esperado:** termina con `=== BUILD OK ===` (2 warnings de `channelNumber`
son preexistentes y normales).

### 1.2 Fase 2 — La tabla de vecinos se llena (60 s)
```powershell
docker run --rm -v "C:/vanet:/root/vanet" oppveinsumo bash /root/vanet/test_fase2.sh
```
**Esperado:** miles de tablas lado EV, decenas lado RSU, y cientos de
entradas `rsu` en tablas de EVs (= el ancla se aprende). Verás la tabla
impresa con columnas NodeType/MAC_Address/ArrivalTime.

### 1.3 Fase 3 — Beaconing adaptativo (120 s)
```powershell
docker run --rm -v "C:/vanet:/root/vanet" oppveinsumo bash /root/vanet/test_fase3b.sh
```
**Esperado:** líneas `BSM-T v=<velocidad> ... T=<intervalo>`. Comprueba la
fórmula a mano: T ≈ 7.5/(v+0.1), acotado [0.2, 2]:
- v=0 (detenido) → T=2 s
- v≈4.7 → T≈1.57 s | v≈15 → T≈0.5 s
- T=0.2 con v baja = EV crítico (SoC≤15%) — correcto, es el override.

### 1.4 Fase 4 — Routing de ida multi-salto + DTN (60 s)
```powershell
docker run --rm -v "C:/vanet:/root/vanet" oppveinsumo bash /root/vanet/test_fase4.sh
```
**Esperado (aprox.):** ~24 HELP_REQUEST (mezcla prio 0 y 1), llegadas al RSU
con `hops=1..4` (¡el multi-salto es la prueba reina!), custodias DTN con
`custodyDelivered ≈ custodyStored` y `custodyExpired` bajo.

### 1.5 Fases 5+6 — Vuelta + Alg. 2 completo (400 s, ~5 min)
```powershell
docker run --rm -v "C:/vanet:/root/vanet" oppveinsumo bash /root/vanet/test_fase6.sh
```
**Esperado (aprox., con la misma semilla actual):**
- `ARRIVAL llegados al RSU: >20` y `OCCUPIED activados: 5` con líneas
  `llego (SoC=X%): slot CSx_SlotY -> OCCUPIED, ETF=Z s`.
  **Comprueba el ETF a mano:** Z ≈ (0.85−SoC)·35000·3600/22000.
  Ej.: SoC=10.45% → (0.85−0.1045)·35000·3600/22000 ≈ 4269 s ✓
- `Total no-shows: 1` (EV 34 — real, es un crítico que nunca llega).
- Cola: varios `CRITICO sin slot -> encolado` y al menos
  `sirviendo de la cola a EV 286 (espero ~356 s)` ← el slot liberado por el
  no-show se lo dio a un crítico en espera. ESTE es el control de admisión.
- `REJECT EV xxx (sugerencia CS1, espera ~2900 s)` para no-críticos.
- Vuelta: `CSReply entregadas: 7 | ACKs en RSU: 7` (100%).
- `=== Errores runtime ===  ninguno`.

### 1.6 Fase 7 — La tabla comparativa completa (4 corridas, ~10 min)
```powershell
docker run --rm -v "C:/vanet:/root/vanet" oppveinsumo bash /root/vanet/run_comparison.sh
```
**Esperado:** la tabla de `RESULTADOS_CAREV.md` (PDR ida 97.7% CARE-V vs
48.0% sin DTN vs 76.8% unicast...). Deja los archivos:
- `veins\examples\reto_mapa_grande\tabla_carev.txt`
- `veins\examples\reto_mapa_grande\comparativa_carev.png` ← ábrela, son las
  4 gráficas de barras para las diapos.

> Nota: los números pueden variar ±10-20% entre corridas (el canal 802.11p
> es estocástico), pero el ORDEN debe mantenerse: CARE-V ≫ baselines en ida,
> sin-DTN hundido, flooding con overhead alto.

---

## 2. RUTA GRÁFICA (Qtenv): ver el protocolo en vivo

### 2.1 Arrancar

```powershell
docker run -it --rm -v "C:/vanet:/root/vanet" -e DISPLAY=host.docker.internal:0.0 oppveinsumo bash
```
Dentro del contenedor (pegar el bloque completo):
```bash
export OPP_ENV_VERSION=1; export OMNETPP_ROOT=/root/vanet/omnetpp-6.3.0
source /root/vanet/omnetpp-6.3.0/setenv -q
export LD_LIBRARY_PATH=/root/vanet/omnetpp-6.3.0/lib:$LD_LIBRARY_PATH
python3 /root/vanet/veins/bin/veins_launchd -c sumo -p 9999 &
cd /root/vanet/veins/examples/reto_mapa_grande
../../bin/veins_run -M release -- -u Qtenv -c CAREV --debug-on-errors=false
```
> Ya NO hacen falta overrides: `[Config CAREV]` lo trae todo. El flag
> `--debug-on-errors=false` es OBLIGATORIO (el ini trae true y Qtenv aborta
> en cualquier excepción interna, aunque esté atrapada).

Se abre Qtenv. Pulsa **RUN** (F5) — verás el mapa con los vehículos moviéndose
y las animaciones de mensajes (líneas entre nodos).

### 2.2 El tour guiado (en orden, ~20 min)

**Paso A — El RSU es tu torre de control.**
En el árbol de módulos (panel izquierdo): `ChargingScenario` → `rsu[0]` →
clic en `appl`. El panel de log de abajo ahora muestra SOLO el RSU. Espera
1-2 min simulados y verás, en este orden:
```
[RSU 10] CS1 SUMO(1124,1589) -> OMNeT(1149,2133.32)     ← conversión de coordenadas
[RSU 10] CSR de EV 88  SoC=36.1%  hops=0                ← solicitud llegando
[RSU 10] -> CSReply EV 88  CS1_SlotA  costo=0.10        ← asignación por C(i,j)
[RSU 10] ACK de EV 88  slot CS1_SlotA  hops=0           ← ciclo cerrado e2e
[RSU 10] CSR de EV 208 SoC=29.9%  hops=3                ← ¡MULTI-SALTO! (hops≥1)
[RSU 10] ARRIVAL de EV 88 recibido (hops=2)             ← llegó a la estación
[RSU 10] EV 88 llego (SoC=35.9%): slot CS1_SlotB -> OCCUPIED, ETF=2812 s
[RSU 10] EV xxx CRITICO sin slot -> encolado (posicion 1)
[RSU 10] no-show: reserva de EV 34 en CS1_SlotA expiro -> FREE
[RSU 10] sirviendo de la cola a EV 286 (espero 356 s)   ← control de admisión
[RSU 10] -> REJECT EV 490 (sugerencia CS1, espera ~2900 s)
```
Cada línea de esas ES una funcionalidad verificada. Anota los `hops≥1`.

**Paso B — Sigue la historia de UN EV.**
Del log del RSU, anota un EV con `hops=3` (ej. EV 208). En el árbol busca el
`node[i]` cuyo `appl` loguee `[EV 208]` (o usa el buscador: Ctrl+F en el
árbol). Abre su `appl` y reconstruye su biografía:
```
[EV 208] BSM-T v=8.2 m/s  N=12  T=0.90 s      ← beaconing adaptativo vivo
[EV 208] HELP_REQUEST reqId=20800000 prio=0 SoC=29.9%
[EV 208] DTN custodia reqId=20800000 hasta t=45   ← (si no tenía vecino útil)
[EV 208] CSReply recibido: CS2_SlotA costo=0.19 hops=4 latencia=180 ms
[EV 208] llegue a CS2 (edge=1) -> ARRIVAL
[EV 208] REJECT: sugerencia CS1 espera ~2900 s; reintento en 290 s  ← (si fue rechazado)
```

**Paso C — Ver un relay trabajando (la cooperación V2V).**
Abre el `appl` de cualquier vehículo intermedio y busca:
```
[EV 310] recibi ARRIVAL de EV 88 ttl=8
[EV 310] ARRIVAL de EV 88 -> nh 452 ttl=7     ← eligió next-hop con F(j) y reenvió
```
Ese vehículo puede ser hasta de combustión: toda la flota coopera.

**Paso D — Ver los mensajes en el canvas.**
Con zoom sobre una zona con vehículos, en cámara lenta (botón "Step" o
ajusta la velocidad de animación): los BSM se ven como transmisiones a todos
los vecinos; un HELP_REQUEST/CSReply como transmisión seguida de UN solo
reenvío (unicast dirigido — compárese con `-c Flooding`, donde verás la
tormenta de retransmisiones).

**Paso E — Ver un EV cargando (SUMO).**
En la ventana de SUMO-GUI (se abre junto a Qtenv si usas launchd con gui;
si no, salta este paso): los EV asignados conducen hasta la estación y se
DETIENEN 30 min en el edge de la estación (antes desaparecían del mapa).

**Paso F — Ver la NNT en vivo (opcional, verboso).**
Cierra y relanza añadiendo `'--*.node[*].appl.debugNnt=true'` al comando.
En el log de cualquier `appl` aparecerá la tabla completa cada vez que llega
un beacon:
```
EVAPP  -->  Vehicle Neighbour Table  CurrNodeAddress=28
NodeType  TreeMsg_ID  MAC_Address ... ArrivalTime
vehicle   0           16          ... 2.38
rsu       0           10          ... 3.10     ← el ancla RSU en la tabla
```
Las entradas desaparecen solas al dejar de oír al vecino (purga).

### 2.3 Comparar contra un baseline en GUI (5 min)

Cierra y relanza con `-c Flooding` en vez de `-c CAREV`:
- Verás la tormenta de broadcast en el canvas al primer HELP_REQUEST.
- En el log del RSU: muchos `CSR de EV` duplicados y REJECTs.
- No existen: custodia, ARRIVAL, cola, no-show con gracia, ETF.

---

## 3. RUTA DE LOGS: revisar corridas completas con calma

### 3.1 Generar un log liviano (~2 MB) y completo
```powershell
docker run --rm -v "C:/vanet:/root/vanet" oppveinsumo bash /root/vanet/run_carev_log.sh 400
```
Queda en `C:\vanet\logs\carev_run.log`. Ábrelo con VS Code / Notepad++.

### 3.2 Qué buscar (Ctrl+F) y qué prueba cada cosa

| Busca | Prueba | Debe verse |
|---|---|---|
| `HELP_REQUEST reqId` | generación de solicitudes | decenas, con `prio=0` y `prio=1` |
| `hops=` en `CSR de EV` | multi-salto de ida | valores 0..4+ |
| `DTN custodia` | store-carry-forward | decenas |
| `CSReply recibido` | vuelta entregada | `hops=` y `latencia=` por entrega |
| `ACK de EV` | ciclo e2e confirmado | uno por CSReply entregado |
| `-> OCCUPIED, ETF=` | ciclo físico + ETF | 5 con ETF coherente con el SoC |
| `no-show` | expiración de reservas | ~1 |
| `encolado` / `sirviendo de la cola` | control de admisión | 5-7 / ≥1 |
| `sugerencia` | REJECT informativo | espera ~2900 s |
| `RUNTIME ERROR` | salud general | CERO resultados |

### 3.3 Contarlos rápido en PowerShell (sin abrir el archivo)
```powershell
$L = "C:\vanet\logs\carev_run.log"
(Select-String $L -Pattern "HELP_REQUEST reqId").Count
(Select-String $L -Pattern "CSReply recibido").Count
(Select-String $L -Pattern "ACK de EV").Count
(Select-String $L -Pattern "OCCUPIED, ETF=").Count
(Select-String $L -Pattern "sirviendo de la cola").Count
(Select-String $L -Pattern "RUNTIME ERROR").Count   # debe dar 0
```

### 3.4 Los escalares crudos (la fuente de la tabla)
Los `.sca` de la comparativa quedan en
`veins\examples\reto_mapa_grande\results_cmp\{flood,unicast,carev,carev_nodtn}\`.
Cada línea `scalar <modulo> <nombre> <valor>` es un contador de un nodo.
`compare_carev.py` solo los suma — puedes auditar cualquier celda de la tabla:
```powershell
Select-String "C:\vanet\veins\examples\reto_mapa_grande\results_cmp\carev\*.sca" -Pattern "scalar .* ackReceived"
```

---

## 4. Cómo pasarme cosas para que las revise yo

- **Log completo:** `run_carev_log.sh` (§3.1) y dime "revisa el log".
- **Fragmento:** pégalo directo al chat.
- **Desde Qtenv:** Ctrl+A + Ctrl+C en el panel de log → pegar en un .txt
  dentro de `C:\vanet` (no hay opción de guardar en esta versión).

## 5. Problemas conocidos y su solución

| Síntoma | Causa | Solución |
|---|---|---|
| `error during connect ... dockerDesktopLinuxEngine` | Docker Desktop cerrado | abrirlo y esperar ~1 min |
| Qtenv aborta con stack trace gigante | `debug-on-errors=true` del ini | añadir `--debug-on-errors=false` |
| Qtenv no abre ventana | XLaunch sin "Disable access control" | relanzar XLaunch bien configurado |
| Corrida tarda 40+ min | log a nivel `detail`/banners (GBs por el mount) | usar los scripts (ya vienen con `info` + sin banners) |
| Tabla con todo en 0 | faltó `--**.scalar-recording=true` | usar los scripts (ya lo traen) |
| `liboppnedxml_dbg.so not found` | falta `LD_LIBRARY_PATH` | usar los scripts / exportarlo como en §2.1 |
| Números distintos a los míos | canal estocástico, otra semilla | el ORDEN debe mantenerse (§1.6 nota) |
