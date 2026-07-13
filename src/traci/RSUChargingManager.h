//
// RSUChargingManager.h — Gestor RSU del servicio de carga (Parte 3)
//
// Recibe CSR por el CCH, ejecuta la seleccion optima de slot con la misma
// funcion de costo de la Parte 4:
//      C(i,j) = alpha*dist_norm + beta*wait_norm + gamma*urgencia(SoC)
// y responde con CSReply (estacion + slot) por el CCH. Mantiene el estado
// FREE/RESERVED/OCCUPIED de los 6 slots (2 estaciones x 3 slots).
//
#pragma once

#include <map>
#include <vector>
#include <string>

#include "veins/modules/application/ieee80211p/DemoBaseApplLayer.h"
#include "veins/modules/application/traci/beacon.h"

namespace veins {

class EVChargingMsg;

class VEINS_API RSUChargingManager : public DemoBaseApplLayer {
public:
    void initialize(int stage) override;
    void finish() override;

protected:
    void onWSM(BaseFrame1609_4* frame) override;
    void onWSA(DemoServiceAdvertisment* wsa) override;
    void handleSelfMsg(cMessage* msg) override;

private:
    // ---- Parametros de la funcion de costo (NED) ----
    double alpha, beta, gamma, deltaW;
    double distScale, waitScale, avgServiceTime;
    std::string station1Id, station2Id;
    int totalSlots;

    // ---- Parametros Alg. 2 (Fase 6) ----
    double targetSoc, slotPowerW, batteryCapWh;
    double consumptionWhPerKm, rangeSafety, speedAssumed;
    double reserveMargin;

    // ---- Estado de slots ----
    enum SlotState { FREE, RESERVED, OCCUPIED };
    struct Station {
        std::string id;
        double x, y;
        std::string edge;                   // edge SUMO (destino real del EV)
        std::vector<std::string> slots;     // ids de los chargingStation (slots)
    };
    std::map<std::string, Station> stations;          // CS1, CS2
    std::map<std::string, SlotState> slotState;       // slotId -> estado
    std::map<std::string, int> slotOwner;             // slotId -> EV id (-1 libre)
    std::map<int, std::string> evAssignment;          // EV id -> slotId

    // ---- Alg. 2 (Fase 6): datos finos por slot ----
    std::map<std::string, double> resSoc;             // SoC del reservante
    std::map<std::string, simtime_t> reserveDeadline; // expiracion de la reserva
    std::map<std::string, double> occSoc;             // SoC del ocupante al llegar
    std::map<std::string, simtime_t> occSince;        // t de llegada (ARRIVAL)

    // ---- Cola de criticos (control de admision) ----
    struct QueueItem {
        EVChargingMsg* req;                // dup() de la solicitud original
        simtime_t queuedAt;
    };
    std::vector<QueueItem> criticalQueue;

    // ---- CARE-V: NNT del RSU (vecinos vehiculares para la vuelta) ----
    BeaconList nnt;
    double nntPurgeTtl;
    bool debugNnt;
    bool debugProto;

    // ---- CARE-V: vuelta RSU->EV (Fase 5) ----
    double replyPersistLow, replyPersistHigh;   // [s]
    double carevRange;                           // [m]
    // Pesos de F(j) de la vuelta (sin penal; defaults 0.45/0.30/0.20)
    double fWprog, fWlet, fWalign;
    struct RsuCustodyItem {
        EVChargingMsg* msg;
        simtime_t storedAt;
    };
    std::vector<RsuCustodyItem> rsuCustody;      // respuestas esperando salida

    // Metricas Fase 5
    long replyRouted = 0;        // respuestas encaminadas (1er salto logrado)
    long ackReceived = 0;        // ACKs que volvieron (vuelta confirmada e2e)
    long rsuCustodyStored = 0;
    long rsuCustodyDelivered = 0;
    long rsuCustodyExpired = 0;

    // Metricas Fase 6
    long noShow = 0;             // reservas expiradas sin ARRIVAL
    long queuedCritical = 0;     // criticos encolados (en vez de REJECT)
    long queueServed = 0;        // criticos servidos al liberarse slot
    long slotsFreed = 0;         // OCCUPIED -> FREE (carga completa estimada)
    long arrivals = 0;           // ARRIVAL recibidos

    // ---- Metricas (Tabla 1.5) ----
    long csrReceived = 0;
    long csReplySent = 0;
    long assignedOk = 0;
    long rejected = 0;
    simtime_t latencySum = SIMTIME_ZERO;   // suma de latencias CSR->CSReply (aprox.)

    // ---- Helpers ----
    // Beacon periodico (WSA-like) para que los EVs descubran al RSU (modo unicast)
    cMessage* beaconTimer = nullptr;
    double beaconInterval;
    void sendRsuBeacon();

    void setupStations();
    int busyCount(const std::string& st) const;
    double stationWait(const std::string& st) const;
    double cost(double distM, double waitS, double soc) const;
    // Devuelve slotId asignado (RESERVED) o "" si REJECT
    std::string assignSlot(int evId, double soc, double evX, double evY,
                           std::string& outStation, double& outCost);
    double dist(double x1, double y1, double x2, double y2) const;

    // ---- CARE-V (Fase 5): encaminar la respuesta hacia el EV ----
    bool routeReply(EVChargingMsg* m);           // directo -> ruta inv. -> greedy
    int chooseNextHopRsu(const Coord& dest, const EVChargingMsg* m);
    Coord predictedSrcPos(const EVChargingMsg* m) const;
    void tryRsuCustody(EVChargingMsg* m);        // asume propiedad de m
    void flushRsuCustody();                      // reintenta al oir cada BSM

    // ---- CARE-V (Fase 6): Alg. 2 completo ----
    bool stationsConverted = false;     // coords de estacion ya en sistema OMNeT
    void convertStationCoords();        // SUMO -> OMNeT (lazy: requiere TraCI vivo)
    void processRequest(const EVChargingMsg* msg); // asigna/encola/rechaza + responde
    double etf(const std::string& slot) const;     // [s] tiempo hasta liberarse
    double stationWaitEtf(const std::string& st) const; // espera = min ETF
    bool reachable(double soc, double distM) const; // restriccion de alcance
    std::string leastLoadedStation() const;         // sugerencia en REJECT
    bool hasFreeSlot() const;
    bool inQueue(int evId) const;
    void checkReservations();                       // expira no-shows
    void releaseCharged();                          // OCCUPIED->FREE al llegar a target
    void serveCriticalQueue();                      // sirve 1 critico si hay slot
};

} // namespace veins
