//
// EVChargingApp.h — Aplicacion de carga en el EV (Parte 3)
//
// Emite un CSR por el CCH cuando SoC < socThreshold, recibe el CSReply de la
// RSU, confirma la reserva por el SCH y se redirige a la estacion asignada via
// TraCI. Soporta dos estrategias de difusion del CSR: FLOODING (broadcast con
// TTL) y UNICAST (al RSU conocido, con fallback a broadcast).
//
#pragma once

#include <set>
#include <vector>

#include "veins/modules/application/ieee80211p/DemoBaseApplLayer.h"
#include "veins/modules/application/traci/beacon.h"

namespace veins {

class EVChargingMsg;

class VEINS_API EVChargingApp : public DemoBaseApplLayer {
public:
    void initialize(int stage) override;
    void finish() override;

protected:
    void onWSM(BaseFrame1609_4* frame) override;
    void onWSA(DemoServiceAdvertisment* wsa) override;
    void handleSelfMsg(cMessage* msg) override;
    void handlePositionUpdate(cObject* obj) override;

private:
    enum Strategy { FLOODING, UNICAST, CAREV };

    // Parametros (NED)
    double socThreshold;       // umbral de carga [%], p.ej. 50
    int cchChannel;            // 178
    int schChannel;            // 180
    Strategy strategy;         // flooding / unicast / carev
    int csrTtl;                // TTL para flooding/multihop

    // ---- CARE-V: BSM + NNT (Fase 2) ----
    bool sendEvBsm;            // emitir BSM vehicular
    double evBeaconInterval;   // [s] intervalo BSM fijo (si no adaptativo)
    double nntPurgeFactor;     // TTL de purga = factor * intervalo

    // ---- CARE-V: beaconing adaptativo (Fase 3) ----
    bool adaptiveBeaconing;
    double beaconTmin, beaconTmax, beaconK;
    int densityNmax;

    // ---- CARE-V: routing greedy-predictivo + DTN (Fase 4) ----
    double tPersistLow, tPersistHigh;  // [s] persistencia por prioridad
    int carevTtlHops;
    double carevRange;                 // [m] alcance radio (LET/progreso)
    // Pesos de F(j) expuestos como parametros para analisis de sensibilidad
    // (defaults = valores de diseno 0.45/0.30/0.20/0.05, propuesta 8.2)
    double fWprog, fWlet, fWalign, fWpenal;

    struct CustodyItem {
        EVChargingMsg* msg;
        simtime_t storedAt;
    };
    std::vector<CustodyItem> custody;  // buffer DTN (store-carry-forward)
    std::set<long> seenKeys;           // dedup: clave compuesta (reqId, msgType)
    int reqSeq = 0;                    // secuencia local para reqId
    int lastReqPriority = 0;           // para escalar ASSIST -> CRITICAL
    Coord knownRsuPos;                 // posicion del RSU ancla (WSA/BSM)

    // ---- CARE-V: vuelta RSU->EV + backoff (Fase 5) ----
    double rejectBackoff;              // [s] espera tras REJECT
    simtime_t nextRetryAt = SIMTIME_ZERO;

    // ---- CARE-V: ARRIVAL robusto (Fase 6) ----
    int arrivalRetries = 0;            // retransmisiones ciegas del ARRIVAL
    simtime_t nextArrivalRetry = SIMTIME_ZERO;

    // Metricas CARE-V
    long helpForwarded = 0;            // reenvios como relay (hacia RSU)
    long recoRelayed = 0;              // reenvios de recomendaciones (vuelta)
    long ackSent = 0;
    long arrivalSent = 0;              // ARRIVAL emitidos al llegar (Fase 6)
    long bsmSent = 0;                  // beacons emitidos (overhead honesto)
    long custodyStored = 0;
    long custodyDelivered = 0;
    long custodyExpired = 0;
    double custodyTimeSum = 0;         // [s] tiempo total en custodia
    double socAssistThreshold; // [%]
    double socCriticalThreshold; // [%]
    bool debugNnt;             // volcados de tabla NNT (muy verboso)
    bool debugCarev;           // eventos del protocolo (bajo volumen)
    bool debugProto;           // desglose de decisiones (demostracion)

    BeaconList nnt;            // tabla de vecinos del EV
    cMessage* bsmTimer = nullptr;
    double lastHeading = 0;    // rumbo retenido cuando v ~ 0
    int batteryStatus = -1;    // -1 sin consultar, 0 sin bateria, 1 con bateria
    double maxCapWh = -1;      // capacidad maxima cacheada (no cambia)

    // Estado
    bool chargingRequested = false;
    bool replyReceived = false;
    bool arrived = false;
    std::string assignedStation;
    std::string assignedSlot;
    std::string assignedEdge;          // edge SUMO de la estacion (Fase 6)
    double assignedX = -1, assignedY = -1; // coords para detectar llegada
    int knownRsuId = -1;       // ultimo RSU oido (para unicast)
    simtime_t csrSentAt = SIMTIME_ZERO;

    // Metricas
    long csrSent = 0;
    long csrRelayed = 0;       // reenvios por flooding (overhead)
    double latencySum = 0;     // suma de latencias CSR->CSReply [s]
    long latencyCount = 0;

    double readSoC();
    void sendCSR();
    void sendOnSch(int msgType);   // CONFIRM / ARRIVAL

    // ---- CARE-V (Fase 2) ----
    void sendBSM();                       // beacon vehicular con cinematica
    int socClassOf(double socPct) const;  // 0=NORMAL 1=ASSIST 2=CRITICAL
    double currentHeading();              // rumbo [rad] via TraCI (0=este, pi/2=norte)
    double currentSpeedMs();              // velocidad [m/s] via TraCI

    // ---- CARE-V (Fase 3) ----
    double nextBeaconInterval();          // T adaptativo (velocidad/densidad/critico)
    double nntPurgeTtl() const;           // TTL de purga coherente con T maximo

    // ---- CARE-V (Fase 4) ----
    void sendHelpRequest(int priority);   // crea y encamina el HELP_REQUEST
    bool forwardCarev(EVChargingMsg* m);  // unicast al mejor salto; false => DTN
    int chooseNextHop(const EVChargingMsg* m); // argmax F(j); -1 sin candidato
    void tryCustody(EVChargingMsg* m);    // asume propiedad de m
    void flushCustody();                  // reintenta/expira el buffer DTN
    bool isInPath(const EVChargingMsg* m, long id) const; // anti-loop

    // ---- CARE-V (Fase 5: vuelta RSU->EV) ----
    void relayTowardRsu(EVChargingMsg* msg);   // relay de CSR/ACK/ARRIVAL (ida)
    void relayReply(EVChargingMsg* msg);       // relay de RECOMMENDATION/REJECT
    bool forwardReply(EVChargingMsg* m);       // ruta inversa -> prediccion -> DTN
    Coord predictedSrcPos(const EVChargingMsg* m) const; // posicion predicha del EV
    void sendToRsuCarev(int msgType);           // ACK/ARRIVAL encaminado al RSU
    static long dedupKey(int msgType, long reqId) { return reqId * 8 + msgType; }
};

} // namespace veins
