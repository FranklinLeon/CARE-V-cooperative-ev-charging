//
// RSUChargingManager.cc — Gestor RSU del servicio de carga (Parte 3)
//
#include "veins/modules/application/traci/RSUChargingManager.h"
#include "veins/modules/application/traci/EVChargingMsg_m.h"
#include "veins/modules/mobility/traci/TraCIScenarioManager.h"

#include <cmath>

using namespace veins;

Define_Module(veins::RSUChargingManager);

void RSUChargingManager::initialize(int stage)
{
    DemoBaseApplLayer::initialize(stage);
    if (stage == 0) {
        // Pesos de la funcion de costo (Fase 6: + balance)
        alpha  = par("alpha");
        beta   = par("beta");
        gamma  = par("gamma");
        deltaW = par("deltaW");
        distScale      = par("distScale");
        waitScale      = par("waitScale");
        avgServiceTime = par("avgServiceTime");
        targetSoc          = par("targetSoc");
        slotPowerW         = par("slotPowerW");
        batteryCapWh       = par("batteryCapWh");
        consumptionWhPerKm = par("consumptionWhPerKm");
        rangeSafety        = par("rangeSafety");
        speedAssumed       = par("speedAssumed");
        reserveMargin      = par("reserveMargin");
        station1Id = par("station1Id").stringValue();
        station2Id = par("station2Id").stringValue();
        totalSlots = par("totalSlots");

        beaconInterval = par("beaconInterval");
        nntPurgeTtl    = par("nntPurgeTtl");
        debugNnt       = par("debugNnt");
        debugProto     = par("debugProto");
        replyPersistLow  = par("replyPersistLow");
        replyPersistHigh = par("replyPersistHigh");
        carevRange       = par("carevRange");
        fWprog           = par("fWprog");
        fWlet            = par("fWlet");
        fWalign          = par("fWalign");

        setupStations();

        // Anunciar el servicio periodicamente para que los EVs descubran al RSU
        beaconTimer = new cMessage("rsuBeacon");
        scheduleAt(simTime() + uniform(0, beaconInterval), beaconTimer);

        EV << "[RSU " << myId << "] ChargingManager activo. "
           << "C(i,j)=" << alpha << "*dist + " << beta << "*wait + "
           << gamma << "*urgencia | estaciones: " << station1Id
           << ", " << station2Id << " (" << totalSlots << " slots c/u)" << endl;
    }
}

void RSUChargingManager::setupStations()
{
    // Coordenadas fisicas de las estaciones (coinciden con slot_manager.STATIONS)
    Station cs1; cs1.id = station1Id; cs1.x = par("station1X"); cs1.y = par("station1Y");
    Station cs2; cs2.id = station2Id; cs2.x = par("station2X"); cs2.y = par("station2Y");
    cs1.edge = par("station1Edge").stringValue();
    cs2.edge = par("station2Edge").stringValue();

    const char* letters[] = {"A", "B", "C"};
    for (int i = 0; i < totalSlots && i < 3; i++) {
        std::string s1 = station1Id + "_Slot" + letters[i];
        std::string s2 = station2Id + "_Slot" + letters[i];
        cs1.slots.push_back(s1);
        cs2.slots.push_back(s2);
        slotState[s1] = FREE; slotOwner[s1] = -1;
        slotState[s2] = FREE; slotOwner[s2] = -1;
    }
    stations[cs1.id] = cs1;
    stations[cs2.id] = cs2;
}

double RSUChargingManager::dist(double x1, double y1, double x2, double y2) const
{
    return std::hypot(x2 - x1, y2 - y1);
}

int RSUChargingManager::busyCount(const std::string& st) const
{
    int n = 0;
    for (const auto& slot : stations.at(st).slots) {
        SlotState s = slotState.at(slot);
        if (s == RESERVED || s == OCCUPIED) n++;
    }
    return n;
}

double RSUChargingManager::stationWait(const std::string& st) const
{
    int total = (int)stations.at(st).slots.size();
    if (total == 0) return avgServiceTime;
    return ((double)busyCount(st) / total) * avgServiceTime;
}

// ===========================================================================
// CARE-V Fase 6 — Alg. 2: ETF, alcance, expiracion y cola de criticos
// ===========================================================================

double RSUChargingManager::etf(const std::string& slot) const
{
    // Tiempo estimado [s] hasta que el slot quede FREE
    SlotState s = slotState.at(slot);
    if (s == FREE) return 0;
    if (s == RESERVED) {
        // ETA restante del reservante + su ciclo de carga completo
        double etaLeft = std::max(0.0, (reserveDeadline.count(slot)
                             ? (reserveDeadline.at(slot) - simTime()).dbl() : 0.0));
        double soc = resSoc.count(slot) ? resSoc.at(slot) : 0.4;
        double chargeS = std::max(0.0, (targetSoc - soc)) * batteryCapWh * 3600.0 / slotPowerW;
        return etaLeft + chargeS;
    }
    // OCCUPIED: estimar el SoC actual del ocupante por potencia*tiempo
    double soc0 = occSoc.count(slot) ? occSoc.at(slot) : 0.4;
    double dt = occSince.count(slot) ? (simTime() - occSince.at(slot)).dbl() : 0.0;
    double socEst = std::min(targetSoc, soc0 + slotPowerW * dt / (batteryCapWh * 3600.0));
    return std::max(0.0, (targetSoc - socEst)) * batteryCapWh * 3600.0 / slotPowerW;
}

double RSUChargingManager::stationWaitEtf(const std::string& st) const
{
    // Espera = ETF minimo entre los slots (primero en liberarse)
    double best = -1;
    for (const auto& slot : stations.at(st).slots) {
        double e = etf(slot);
        if (e <= 0) return 0;                    // hay slot FREE
        if (best < 0 || e < best) best = e;
    }
    return best < 0 ? 0 : best;
}

bool RSUChargingManager::reachable(double soc, double distM) const
{
    // rango [m] = SoC * capacidad [Wh] / consumo [Wh/m], con factor de seguridad
    double rangeM = soc * batteryCapWh / (consumptionWhPerKm / 1000.0);
    return distM <= rangeM * rangeSafety;
}

std::string RSUChargingManager::leastLoadedStation() const
{
    std::string best;
    double bestLoad = 2.0;
    for (const auto& kv : stations) {
        double load = (double)busyCount(kv.first) / std::max(1, (int)kv.second.slots.size());
        if (load < bestLoad) { bestLoad = load; best = kv.first; }
    }
    return best;
}

bool RSUChargingManager::hasFreeSlot() const
{
    for (const auto& kv : slotState)
        if (kv.second == FREE) return true;
    return false;
}

bool RSUChargingManager::inQueue(int evId) const
{
    for (const auto& q : criticalQueue)
        if ((int)q.req->getSenderId() == evId) return true;
    return false;
}

double RSUChargingManager::cost(double distM, double waitS, double soc) const
{
    double d = std::min(distM / distScale, 1.0);
    double w = std::min(waitS / waitScale, 1.0);
    double u = std::max(0.0, std::min(soc, 1.0)); // menor SoC => menor costo => prioridad
    return alpha * d + beta * w + gamma * u;      // (el balance se suma en assignSlot)
}

std::string RSUChargingManager::assignSlot(int evId, double soc, double evX, double evY,
                                           std::string& outStation, double& outCost)
{
    // Si el EV ya tiene asignacion, devolverla (idempotente)
    auto it = evAssignment.find(evId);
    if (it != evAssignment.end()) {
        outStation = stations.count(station1Id) &&
                     it->second.rfind(station1Id, 0) == 0 ? station1Id : station2Id;
        outCost = 0;
        return it->second;
    }

    std::string bestSlot = "";
    std::string bestStation = "";
    double bestCost = 1e18;

    for (const auto& kv : stations) {
        const Station& cs = kv.second;
        double d = dist(evX, evY, cs.x, cs.y);

        // Restriccion de alcance: no recomendar lo que el EV no puede alcanzar
        if (!reachable(soc, d)) {
            if (debugProto)
                EV << "  [ALG2 RSU->EV " << evId << "] " << cs.id
                   << " DESCARTADA: fuera de alcance (dist=" << d
                   << "m, SoC=" << soc * 100 << "%)" << endl;
            continue;
        }

        // Primer slot FREE de la estacion
        std::string freeSlot = "";
        for (const auto& slot : cs.slots) {
            if (slotState[slot] == FREE) { freeSlot = slot; break; }
        }
        double w = stationWaitEtf(cs.id);
        double b = (double)busyCount(cs.id) / std::max(1, (int)cs.slots.size());
        if (freeSlot.empty()) {
            if (debugProto)
                EV << "  [ALG2 RSU->EV " << evId << "] " << cs.id
                   << " SIN slot libre (espera ETF=" << w << "s, ocupacion="
                   << b * 100 << "%)" << endl;
            continue;
        }

        // C(i,j) = a*dist + b*wait(ETF) + g*SoC + d*balance
        double c = cost(d, w, soc) + deltaW * b;
        // ALG.2 — desglose del costo por estacion (demostracion)
        if (debugProto)
            EV << "  [ALG2 RSU->EV " << evId << "] " << cs.id << " slot " << freeSlot
               << " C=" << c << " = 0.40*(" << d << "/5000) + 0.30*(" << w
               << "/2700) + 0.20*" << soc << " + 0.10*" << b << endl;
        if (c < bestCost) {
            bestCost = c; bestSlot = freeSlot; bestStation = cs.id;
        }
    }

    if (bestSlot.empty()) {
        rejected++;
        outStation = ""; outCost = 0;
        return "";
    }

    slotState[bestSlot] = RESERVED;
    slotOwner[bestSlot] = evId;
    evAssignment[evId] = bestSlot;
    resSoc[bestSlot] = soc;
    // Reserva con expiracion: ETA (dist/vel urbana) + margen => si el EV no
    // llega (no-show), el slot se libera solo y sirve a la cola
    double eta = dist(evX, evY, stations[bestStation].x, stations[bestStation].y) / speedAssumed;
    reserveDeadline[bestSlot] = simTime() + eta + reserveMargin;
    assignedOk++;
    outStation = bestStation;
    outCost = bestCost;
    if (debugProto)
        EV << "[ALG2 RSU->EV " << evId << "] GANA " << bestSlot << " (costo minimo "
           << bestCost << ") -> RESERVED, expira en t=" << reserveDeadline[bestSlot]
           << " si no llega" << endl;
    return bestSlot;
}

void RSUChargingManager::checkReservations()
{
    for (auto& kv : slotState) {
        if (kv.second != RESERVED) continue;
        if (!reserveDeadline.count(kv.first) || simTime() < reserveDeadline.at(kv.first)) continue;
        int ev = slotOwner[kv.first];
        kv.second = FREE;
        slotOwner[kv.first] = -1;
        evAssignment.erase(ev);
        reserveDeadline.erase(kv.first);
        noShow++;
        EV << "[RSU " << myId << "] no-show: reserva de EV " << ev << " en "
           << kv.first << " expiro -> FREE" << endl;
    }
}

void RSUChargingManager::releaseCharged()
{
    for (auto& kv : slotState) {
        if (kv.second != OCCUPIED) continue;
        if (etf(kv.first) > 0) continue;         // aun cargando
        int ev = slotOwner[kv.first];
        kv.second = FREE;
        slotOwner[kv.first] = -1;
        evAssignment.erase(ev);
        occSoc.erase(kv.first);
        occSince.erase(kv.first);
        slotsFreed++;
        EV << "[RSU " << myId << "] EV " << ev << " completo su carga: "
           << kv.first << " -> FREE" << endl;
    }
}

void RSUChargingManager::serveCriticalQueue()
{
    // Sirve UN critico por tick (evita bucles si la reasignacion falla)
    if (criticalQueue.empty() || !hasFreeSlot()) return;
    QueueItem item = criticalQueue.front();
    criticalQueue.erase(criticalQueue.begin());
    queueServed++;
    EV << "[RSU " << myId << "] sirviendo de la cola a EV "
       << item.req->getSenderId() << " (espero "
       << (simTime() - item.queuedAt) << " s)" << endl;
    // Re-estampar t0: separa la latencia de RED de la espera de admision
    // (la prediccion con el t0 original extrapolaria minutos de movimiento)
    item.req->setT0(simTime());
    processRequest(item.req);
    delete item.req;
}

// ===========================================================================
// CARE-V Fase 5 — vuelta RSU->EV: ruta inversa + prediccion + custodia
// ===========================================================================

Coord RSUChargingManager::predictedSrcPos(const EVChargingMsg* m) const
{
    double dt = (simTime() - m->getT0()).dbl();
    Coord delta = Heading(m->getSrcHeading0()).toCoord(m->getSrcSpeed0() * dt);
    return Coord(m->getSrcX0() + delta.x, m->getSrcY0() + delta.y);
}

int RSUChargingManager::chooseNextHopRsu(const Coord& dest, const EVChargingMsg* m)
{
    // Version RSU de F(j): igual que en el EV pero con velocidad propia = 0
    const double W1 = fWprog, W2 = fWlet, W3 = fWalign;
    const double LET_CAP = 30.0;
    double dSelf = curPosition.distance(dest);

    int best = -1;
    double bestF = 0;
    BeaconList::NeighborInfo nb;
    for (int i = 0; nnt.GetEntryAt(i, nb); i++) {
        if (nb.id == (int)m->getTargetId()) continue;  // el destino directo ya se probo
        double prog = dSelf - nb.pos.distance(dest);
        if (prog <= 0) continue;

        double a = -nb.speedX, b = -nb.speedY;         // vel. relativa (RSU estatico)
        double c = curPosition.x - nb.pos.x, d = curPosition.y - nb.pos.y;
        double v2 = a * a + b * b;
        double let;
        if (v2 < 1e-6) {
            let = LET_CAP;
        } else {
            double disc = v2 * carevRange * carevRange - std::pow(a * d - b * c, 2);
            let = disc <= 0 ? 0 : (-(a * c + b * d) + std::sqrt(disc)) / v2;
            let = std::max(0.0, std::min(let, LET_CAP));
        }
        double align = 0;
        double vn = std::hypot(nb.speedX, nb.speedY);
        double dn = nb.pos.distance(dest);
        if (vn > 0.5 && dn > 1.0)
            align = (nb.speedX * (dest.x - nb.pos.x) + nb.speedY * (dest.y - nb.pos.y)) / (vn * dn);

        double F = W1 * std::min(prog / carevRange, 1.0) + W2 * (let / LET_CAP)
                 + W3 * std::max(0.0, align);
        if (F > bestF) {
            bestF = F;
            best = nb.id;
        }
    }
    return best;
}

bool RSUChargingManager::routeReply(EVChargingMsg* m)
{
    int target = (int)m->getTargetId();

    // 1) El EV sigue en rango del RSU: entrega directa
    if (nnt.SearchBeaconNodeID(target)) {
        populateWSM(m, target);
        sendDown(m);
        return true;
    }
    // 2) Ruta inversa: el ultimo relay de la ida suele seguir cerca
    while (m->getPathArraySize() > 0) {
        long cand = m->getPath(m->getPathArraySize() - 1);
        m->setPathArraySize(m->getPathArraySize() - 1);
        if (cand == target) continue;
        if (nnt.SearchBeaconNodeID((int)cand)) {
            populateWSM(m, cand);
            sendDown(m);
            return true;
        }
    }
    // 3) Greedy hacia la posicion predicha del EV
    Coord pred = predictedSrcPos(m);
    m->setDestX(pred.x);
    m->setDestY(pred.y);
    int nh = chooseNextHopRsu(pred, m);
    if (nh >= 0) {
        populateWSM(m, nh);
        sendDown(m);
        return true;
    }
    return false;
}

void RSUChargingManager::tryRsuCustody(EVChargingMsg* m)
{
    if (m->getDeadline() > SIMTIME_ZERO && simTime() < m->getDeadline()) {
        rsuCustody.push_back({m, simTime()});
        rsuCustodyStored++;
        EV << "[RSU " << myId << "] respuesta a EV " << m->getTargetId()
           << " en custodia hasta t=" << m->getDeadline() << endl;
    } else {
        rsuCustodyExpired++;
        delete m;
    }
}

void RSUChargingManager::flushRsuCustody()
{
    for (auto it = rsuCustody.begin(); it != rsuCustody.end();) {
        EVChargingMsg* m = it->msg;
        if (simTime() >= m->getDeadline()) {
            rsuCustodyExpired++;
            delete m;
            it = rsuCustody.erase(it);
            continue;
        }
        if (routeReply(m)) {
            rsuCustodyDelivered++;
            it = rsuCustody.erase(it);   // routeReply consumio el mensaje
        } else {
            ++it;
        }
    }
}

void RSUChargingManager::convertStationCoords()
{
    // Las coords de estacion (params) estan en sistema SUMO; las posiciones de
    // los EV (curPosition/posX) en sistema OMNeT (eje Y invertido + margen).
    // Sin esta conversion las distancias/ETA/llegadas salen corridas ~cientos
    // de metros. Lazy porque la conexion TraCI no existe en initialize().
    if (stationsConverted) return;
    TraCIScenarioManager* mgr = TraCIScenarioManagerAccess().get();
    if (!mgr || !mgr->getConnection()) return;
    for (auto& kv : stations) {
        Coord o = mgr->getConnection()->traci2omnet(TraCICoord(kv.second.x, kv.second.y));
        EV << "[RSU " << myId << "] " << kv.first << " SUMO(" << kv.second.x
           << "," << kv.second.y << ") -> OMNeT(" << o.x << "," << o.y << ")" << endl;
        kv.second.x = o.x;
        kv.second.y = o.y;
    }
    stationsConverted = true;
}

void RSUChargingManager::processRequest(const EVChargingMsg* msg)
{
    convertStationCoords();
    int evId = (int)msg->getSenderId();
    double soc = msg->getSoc();
    bool isCarev = msg->getPathArraySize() > 0;

    std::string station, slot;
    double c;
    slot = assignSlot(evId, soc, msg->getPosX(), msg->getPosY(), station, c);

    // Control de admision: un CRITICO sin slot se ENCOLA, no se rechaza.
    // Se le servira (empujando la recomendacion con la vuelta Fase 5) en
    // cuanto un slot se libere por no-show o por carga completa.
    if (slot.empty() && isCarev && msg->getPriority() == 1) {
        if (!inQueue(evId)) {
            criticalQueue.push_back({msg->dup(), simTime()});
            queuedCritical++;
            EV << "[RSU " << myId << "] EV " << evId << " CRITICO sin slot -> "
               << "encolado (posicion " << criticalQueue.size() << ")" << endl;
        }
        return;
    }

    EVChargingMsg* reply = new EVChargingMsg("CSReply");
    reply->setSenderId(myId);
    reply->setTargetId(evId);
    reply->setChannelNumber(178);            // CCH
    if (slot.empty()) {
        reply->setMsgType(MSG_REJECT);
        // Sugerencia: estacion menos cargada + espera estimada (ETF)
        std::string sug = leastLoadedStation();
        if (!sug.empty()) {
            reply->setStationId(sug.c_str());
            reply->setWaitEst(stationWaitEtf(sug));
        }
        EV << "[RSU " << myId << "] -> REJECT EV " << evId
           << " (sugerencia " << sug << ", espera ~"
           << reply->getWaitEst() << " s)" << endl;
    } else {
        reply->setMsgType(MSG_CSREPLY);
        reply->setStationId(station.c_str());
        reply->setSlotId(slot.c_str());
        reply->setStationX(stations[station].x);
        reply->setStationY(stations[station].y);
        reply->setStationEdge(stations[station].edge.c_str());
        reply->setCost(c);
        reply->setWaitEst(stationWaitEtf(station));
        csReplySent++;
        EV << "[RSU " << myId << "] -> CSReply EV " << evId
           << "  " << slot << "  costo=" << c << endl;
    }
    // CARE-V (path[] presente): encaminar la vuelta con ruta inversa,
    // prediccion y custodia. Baseline: unicast ciego de 1 salto.
    if (isCarev) {
        reply->setReqId(msg->getReqId());
        reply->setPriority(msg->getPriority());
        reply->setSrcX0(msg->getSrcX0());
        reply->setSrcY0(msg->getSrcY0());
        reply->setSrcSpeed0(msg->getSrcSpeed0());
        reply->setSrcHeading0(msg->getSrcHeading0());
        reply->setT0(msg->getT0());
        double persist = (msg->getPriority() == 1 ? replyPersistHigh : replyPersistLow);
        reply->setDeadline(persist > 0 ? simTime() + persist : SIMTIME_ZERO);
        reply->setHopCount(0);
        // copiar el breadcrumb de la ida (se consume como pila en la vuelta)
        reply->setPathArraySize(msg->getPathArraySize());
        for (size_t i = 0; i < msg->getPathArraySize(); i++)
            reply->setPath(i, msg->getPath(i));
        if (routeReply(reply)) replyRouted++;
        else tryRsuCustody(reply);
    } else {
        populateWSM(reply, msg->getSenderId());
        sendDown(reply);
    }
}

void RSUChargingManager::onWSM(BaseFrame1609_4* frame)
{
    EVChargingMsg* msg = dynamic_cast<EVChargingMsg*>(frame);
    if (!msg) { DemoBaseApplLayer::onWSM(frame); return; }

    switch (msg->getMsgType()) {

    case MSG_BSM: {
        // CARE-V: registrar vecinos vehiculares (base para la vuelta RSU->EV)
        if (msg->getSenderId() == myId || msg->getSenderRole() == 1) break;
        nnt.PurgeBeacons(nntPurgeTtl);
        // Misma convencion que el EV: vector velocidad en coords del canvas
        Coord vel = Heading(msg->getHeading()).toCoord(msg->getSpeed());
        nnt.UpsertKinematic("vehicle", (int)msg->getSenderId(), simTime().dbl(),
                            Coord(msg->getPosX(), msg->getPosY()),
                            vel.x, vel.y, msg->getHeading(), 0);
        if (debugNnt) nnt.PrintBeacons(myId, "RSU-NNT");
        // Vecindario actualizado: reintentar respuestas en custodia
        flushRsuCustody();
        break;
    }

    case MSG_CSR: {
        csrReceived++;
        EV << "[RSU " << myId << "] CSR de EV " << msg->getSenderId()
           << "  SoC=" << msg->getSoc() * 100 << "%  hops=" << msg->getHopCount() << endl;
        processRequest(msg);
        break;
    }

    case MSG_CONFIRM: {
        ackReceived++;
        EV << "[RSU " << myId << "] ACK de EV " << msg->getSenderId()
           << "  slot " << msg->getSlotId() << "  hops=" << msg->getHopCount()
           << " (vuelta confirmada extremo a extremo)" << endl;
        break;
    }

    case MSG_ARRIVAL: {
        int evId = (int)msg->getSenderId();
        EV << "[RSU " << myId << "] ARRIVAL de EV " << evId
           << " recibido (hops=" << msg->getHopCount() << ")" << endl;
        auto it = evAssignment.find(evId);
        if (it != evAssignment.end() && slotState[it->second] == RESERVED) {
            slotState[it->second] = OCCUPIED;
            occSoc[it->second] = msg->getSoc();      // base del ETF
            occSince[it->second] = simTime();
            reserveDeadline.erase(it->second);
            arrivals++;
            EV << "[RSU " << myId << "] EV " << evId << " llego (SoC="
               << msg->getSoc() * 100 << "%): slot " << it->second
               << " -> OCCUPIED, ETF=" << etf(it->second) << " s" << endl;
        }
        else if (it == evAssignment.end()) {
            // Llegada tardia: su reserva expiro (no-show) pero si el slot
            // sigue FREE se le re-adjudica; si ya se lo dieron a otro, lo perdio
            std::string slot = msg->getSlotId();
            if (!slot.empty() && slotState.count(slot) && slotState[slot] == FREE) {
                slotState[slot] = OCCUPIED;
                slotOwner[slot] = evId;
                evAssignment[evId] = slot;
                occSoc[slot] = msg->getSoc();
                occSince[slot] = simTime();
                arrivals++;
                EV << "[RSU " << myId << "] EV " << evId << " llego TARDE pero "
                   << slot << " seguia FREE -> re-adjudicado, OCCUPIED" << endl;
            } else {
                EV << "[RSU " << myId << "] EV " << evId << " llego tarde y "
                   << slot << " ya no esta disponible" << endl;
            }
        }
        break;
    }

    default:
        break;
    }
}

void RSUChargingManager::onWSA(DemoServiceAdvertisment* wsa)
{
    // La RSU no actua sobre WSAs ajenas en este escenario.
}

void RSUChargingManager::sendRsuBeacon()
{
    EVChargingMsg* bsm = new EVChargingMsg("rsuBeacon");
    bsm->setMsgType(MSG_BSM);
    bsm->setSenderId(myId);
    bsm->setSenderRole(1);               // RSU: ancla para unicast/carev
    bsm->setPosX(curPosition.x);
    bsm->setPosY(curPosition.y);
    bsm->setChannelNumber(178);          // CCH (WSA de descubrimiento)
    populateWSM(bsm);                     // broadcast
    sendDown(bsm);
}

void RSUChargingManager::handleSelfMsg(cMessage* msg)
{
    if (msg == beaconTimer) {
        sendRsuBeacon();
        // Tick de mantenimiento del Alg. 2 (cada beaconInterval):
        checkReservations();   // libera no-shows
        releaseCharged();      // libera cargas completas (por ETF)
        serveCriticalQueue();  // empuja recomendacion a criticos en espera
        scheduleAt(simTime() + beaconInterval, beaconTimer);
    } else {
        DemoBaseApplLayer::handleSelfMsg(msg);
    }
}

void RSUChargingManager::finish()
{
    if (beaconTimer) {
        cancelAndDelete(beaconTimer);
        beaconTimer = nullptr;
    }
    DemoBaseApplLayer::finish();
    EV << "\n===== RSU " << myId << " - Resumen del servicio de carga =====" << endl;
    EV << "CSR recibidos      : " << csrReceived << endl;
    EV << "CSReply enviados   : " << csReplySent << endl;
    EV << "Slots asignados OK : " << assignedOk << endl;
    EV << "Rechazos (REJECT)  : " << rejected << endl;

    // Respuestas aun en custodia: expiradas
    for (auto& item : rsuCustody) {
        rsuCustodyExpired++;
        delete item.msg;
    }
    rsuCustody.clear();
    // Criticos aun en cola al terminar
    recordScalar("queueLeftover", (long)criticalQueue.size());
    for (auto& q : criticalQueue) delete q.req;
    criticalQueue.clear();

    recordScalar("csrReceived", csrReceived);
    recordScalar("csReplySent", csReplySent);
    recordScalar("assignedOk", assignedOk);
    recordScalar("rejected", rejected);
    recordScalar("replyRouted", replyRouted);
    recordScalar("ackReceived", ackReceived);
    recordScalar("rsuCustodyStored", rsuCustodyStored);
    recordScalar("rsuCustodyDelivered", rsuCustodyDelivered);
    recordScalar("rsuCustodyExpired", rsuCustodyExpired);
    recordScalar("noShow", noShow);
    recordScalar("queuedCritical", queuedCritical);
    recordScalar("queueServed", queueServed);
    recordScalar("slotsFreed", slotsFreed);
    recordScalar("arrivals", arrivals);
}
