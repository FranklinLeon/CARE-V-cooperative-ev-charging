//
// EVChargingApp.cc — Aplicacion de carga en el EV (Parte 3)
//
#include "veins/modules/application/traci/EVChargingApp.h"
#include "veins/modules/application/traci/EVChargingMsg_m.h"

#include <cstdlib>
#include <cstdio>
#include <cmath>

using namespace veins;

Define_Module(veins::EVChargingApp);

void EVChargingApp::initialize(int stage)
{
    DemoBaseApplLayer::initialize(stage);
    if (stage == 0) {
        socThreshold = par("socThreshold");
        cchChannel   = par("cchChannel");
        schChannel   = par("schChannel");
        csrTtl       = par("csrTtl");
        std::string s = par("commStrategy").stringValue();
        strategy = (s == "carev") ? CAREV : (s == "unicast") ? UNICAST : FLOODING;

        // ---- CARE-V: BSM + NNT ----
        sendEvBsm            = par("sendEvBsm");
        evBeaconInterval     = par("evBeaconInterval");
        nntPurgeFactor       = par("nntPurgeFactor");
        socAssistThreshold   = par("socAssistThreshold");
        socCriticalThreshold = par("socCriticalThreshold");
        debugNnt             = par("debugNnt");
        debugCarev           = par("debugCarev");
        debugProto           = par("debugProto");
        adaptiveBeaconing    = par("adaptiveBeaconing");
        beaconTmin           = par("beaconTmin");
        beaconTmax           = par("beaconTmax");
        beaconK              = par("beaconK");
        densityNmax          = par("densityNmax");
        tPersistLow          = par("tPersistLow");
        tPersistHigh         = par("tPersistHigh");
        carevTtlHops         = par("carevTtlHops");
        carevRange           = par("carevRange");
        rejectBackoff        = par("rejectBackoff");
        fWprog               = par("fWprog");
        fWlet                = par("fWlet");
        fWalign              = par("fWalign");
        fWpenal              = par("fWpenal");
        if (strategy == CAREV) sendEvBsm = true;   // carev requiere la NNT

        if (sendEvBsm) {
            bsmTimer = new cMessage("evBsm");
            scheduleAt(simTime() + uniform(0, evBeaconInterval), bsmTimer);
        }

        // Nota: myId aun NO esta asignado en stage 0 (imprimia "[EV 0]" para
        // todos); el modulo se identifica por su path OMNeT en su lugar
        EV << "[" << getParentModule()->getFullName() << "] ChargingApp activo. "
           << "Umbral SoC=" << socThreshold << "%  estrategia=" << s
           << "  BSM=" << (sendEvBsm ? "on" : "off") << endl;
    }
}

int EVChargingApp::socClassOf(double socPct) const
{
    if (socPct <= socCriticalThreshold) return 2;  // CRITICAL
    if (socPct <= socAssistThreshold) return 1;    // ASSIST
    return 0;                                      // NORMAL
}

double EVChargingApp::currentHeading()
{
    // Rumbo TraCI (0=este, pi/2=norte). curSpeed de DemoBaseApplLayer NO sirve:
    // es 0 salvo que setHostSpeed=true en la mobility. Se retiene el ultimo
    // valor valido para vehiculos detenidos.
    try {
        Heading h = mobility->getHeading();
        if (!h.isNan()) lastHeading = h.getRad();
    } catch (...) {
    }
    return lastHeading;
}

double EVChargingApp::currentSpeedMs()
{
    try {
        double s = mobility->getSpeed();
        if (s >= 0) return s;
    } catch (...) {
    }
    return 0.0;
}

double EVChargingApp::nntPurgeTtl() const
{
    // Con beaconing adaptativo el peor caso es Tmax: purgar antes vaciaria la NNT
    return nntPurgeFactor * (adaptiveBeaconing ? beaconTmax : evBeaconInterval);
}

double EVChargingApp::nextBeaconInterval()
{
    if (!adaptiveBeaconing) return evBeaconInterval;

    // T = clamp(Tmin, Tmax, K/(v+eps)): rapido -> refresco frecuente
    double v = currentSpeedMs();
    double T = beaconK / (v + 0.1);

    // Freno por densidad (DCC simplificado): canal concurrido -> espaciar
    if (nnt.CounterBeacons() > densityNmax) T *= 2.0;

    T = std::max(beaconTmin, std::min(beaconTmax, T));

    // Excepcion critica: los vecinos deben poder rastrear a un EV critico
    if (socClassOf(readSoC()) == 2) T = beaconTmin;

    return T;
}

// ===========================================================================
// CARE-V Fase 4 — Alg. 1 (ida): greedy predictivo + custodia DTN
// ===========================================================================

bool EVChargingApp::isInPath(const EVChargingMsg* m, long id) const
{
    for (size_t i = 0; i < m->getPathArraySize(); i++)
        if (m->getPath(i) == id) return true;
    return false;
}

int EVChargingApp::chooseNextHop(const EVChargingMsg* m)
{
    // F(j) = w1*progreso + w2*LET + w3*align - w4*penalSoC   (propuesta §8.2)
    // Pesos parametrizables (defaults de diseno 0.45/0.30/0.20/0.05)
    const double W1 = fWprog, W2 = fWlet, W3 = fWalign, W4 = fWpenal;
    const double LET_CAP = 30.0;   // [s] vida de enlace "suficiente"

    Coord dest(m->getDestX(), m->getDestY());
    double dSelf = curPosition.distance(dest);
    Coord myVel = Heading(currentHeading()).toCoord(currentSpeedMs());

    int best = -1;
    double bestF = 0;
    int nCand = 0;
    // componentes del ganador (para el desglose de demostracion)
    double bF_prog = 0, bF_let = 0, bF_align = 0, bF_penal = 0;
    const char* who = (m->getMsgType() == MSG_CSREPLY || m->getMsgType() == MSG_REJECT)
                          ? "VUELTA" : "IDA";

    BeaconList::NeighborInfo nb;
    for (int i = 0; nnt.GetEntryAt(i, nb); i++) {
        if (nb.typeNode == "rsu") continue;      // la entrega directa ya se probo
        if (isInPath(m, nb.id)) continue;        // anti-loop: no volver atras

        double prog = dSelf - nb.pos.distance(dest);
        if (prog <= 0) continue;                 // solo vecinos que acercan a D
        nCand++;

        // LET: tiempo hasta que j salga del rango r con la cinematica relativa
        double a = myVel.x - nb.speedX, b = myVel.y - nb.speedY;
        double c = curPosition.x - nb.pos.x, d = curPosition.y - nb.pos.y;
        double v2 = a * a + b * b;
        double let;
        if (v2 < 1e-6) {
            let = LET_CAP;                       // misma velocidad: enlace estable
        } else {
            double disc = v2 * carevRange * carevRange - std::pow(a * d - b * c, 2);
            let = disc <= 0 ? 0 : (-(a * c + b * d) + std::sqrt(disc)) / v2;
            let = std::max(0.0, std::min(let, LET_CAP));
        }

        // Alineacion del movimiento del vecino con la direccion al destino
        double align = 0;
        double vn = std::hypot(nb.speedX, nb.speedY);
        double dn = nb.pos.distance(dest);
        if (vn > 0.5 && dn > 1.0)
            align = (nb.speedX * (dest.x - nb.pos.x) + nb.speedY * (dest.y - nb.pos.y)) / (vn * dn);

        double penal = nb.socClass == 2 ? 1.0 : nb.socClass == 1 ? 0.5 : 0.0;

        double c_prog  = W1 * std::min(prog / carevRange, 1.0);
        double c_let   = W2 * (let / LET_CAP);
        double c_align = W3 * std::max(0.0, align);
        double c_penal = W4 * penal;
        double F = c_prog + c_let + c_align - c_penal;

        // ALG.1 — desglose por candidato (demostracion)
        if (debugProto)
            EV << "  [ALG1-" << who << " EV " << myId << "] cand=" << nb.id
               << " F=" << F << " (prog=" << c_prog << " LET=" << c_let
               << " align=" << c_align << " -penalSoC=" << c_penal << ")" << endl;

        if (F > bestF) {
            bestF = F; best = nb.id;
            bF_prog = c_prog; bF_let = c_let; bF_align = c_align; bF_penal = c_penal;
        }
    }
    // ALG.1 — decision final (demostracion)
    if (debugProto) {
        if (best >= 0) {
            // Formatear los pesos a 2 decimales (0.30, no 0.3) para un desglose limpio
            auto w2 = [](double x){ char b[16]; std::snprintf(b, sizeof b, "%.2f", x); return std::string(b); };
            EV << "[ALG1-" << who << " EV " << myId << "] entre " << nCand
               << " candidatos -> GANA vecino " << best << "  F=" << bestF
               << " = " << w2(W1) << "*" << (W1 ? bF_prog/W1 : 0)
               << " + " << w2(W2) << "*" << (W2 ? bF_let/W2 : 0)
               << " + " << w2(W3) << "*" << (W3 ? bF_align/W3 : 0)
               << " - " << w2(W4) << "*" << (W4 ? bF_penal/W4 : 0) << endl;
        }
        else
            EV << "[ALG1-" << who << " EV " << myId
               << "] 0 candidatos utiles -> CUSTODIA DTN" << endl;
    }
    return best;
}

bool EVChargingApp::forwardCarev(EVChargingMsg* m)
{
    // Entrega directa: el RSU esta en la NNT (mensajes con destino RSU)
    int t = m->getMsgType();
    bool towardRsu = (t == MSG_CSR || t == MSG_CONFIRM || t == MSG_ARRIVAL);
    if (towardRsu && nnt.Search_RSU_NNT()) {
        int rsu = nnt.SearchBeaconRSU();
        m->setNextHopId(rsu);
        populateWSM(m, rsu);
        sendDown(m);
        return true;
    }
    int nh = chooseNextHop(m);
    if (nh < 0) return false;                    // sin candidato util -> DTN
    if (debugCarev && t == MSG_ARRIVAL)
        EV << "[EV " << myId << "] ARRIVAL de EV " << m->getSenderId()
           << " -> nh " << nh << " ttl=" << m->getTtl() << endl;
    m->setNextHopId(nh);
    populateWSM(m, nh);
    sendDown(m);
    return true;
}

void EVChargingApp::tryCustody(EVChargingMsg* m)
{
    if (m->getDeadline() > SIMTIME_ZERO && simTime() < m->getDeadline()) {
        custody.push_back({m, simTime()});
        custodyStored++;
        if (debugCarev)
            EV << "[EV " << myId << "] DTN custodia reqId=" << m->getReqId()
               << " hasta t=" << m->getDeadline() << endl;
    } else {
        // Sin custodia posible (ablacion sin-DTN o deadline vencido): si era
        // MI solicitud, permitir el reintento de aplicacion mas adelante —
        // sin esto el EV queda atascado con chargingRequested=true para siempre
        if (m->getMsgType() == MSG_CSR && (int)m->getSenderId() == (int)myId) {
            chargingRequested = false;
            nextRetryAt = simTime() + rejectBackoff;
        }
        custodyExpired++;
        delete m;
    }
}

void EVChargingApp::flushCustody()
{
    for (auto it = custody.begin(); it != custody.end();) {
        EVChargingMsg* m = it->msg;
        if (simTime() >= m->getDeadline()) {
            custodyExpired++;
            // Si era MI solicitud, habilitar el reintento (throttle natural:
            // solo tras vencer la persistencia, nunca por paso de simulacion)
            if (m->getMsgType() == MSG_CSR && (int)m->getSenderId() == (int)myId)
                chargingRequested = false;
            delete m;
            it = custody.erase(it);
            continue;
        }
        // Solicitud creada antes de conocer el ancla RSU: completarla ahora
        if (m->getMsgType() == MSG_CSR && (int)m->getTargetId() == -1 && knownRsuId != -1) {
            m->setTargetId(knownRsuId);
            m->setDestX(knownRsuPos.x);
            m->setDestY(knownRsuPos.y);
        }
        // Despachar segun direccion: vuelta (reply) o ida (hacia RSU)
        int t = m->getMsgType();
        bool sent;
        if (t == MSG_CSREPLY || t == MSG_REJECT)
            sent = forwardReply(m);
        else
            sent = ((int)m->getTargetId() != -1) && forwardCarev(m);
        if (sent) {
            custodyDelivered++;
            custodyTimeSum += (simTime() - it->storedAt).dbl();
            it = custody.erase(it);              // el forward consumio el mensaje
        } else {
            ++it;
        }
    }
}

void EVChargingApp::sendHelpRequest(int priority)
{
    EVChargingMsg* req = new EVChargingMsg("HelpRequest");
    req->setMsgType(MSG_CSR);
    req->setSenderId(myId);
    req->setSenderRole(0);
    req->setSoc(readSoC() / 100.0);
    req->setPosX(curPosition.x);
    req->setPosY(curPosition.y);
    req->setSpeed(currentSpeedMs());
    req->setHeading(currentHeading());
    // Cinematica de origen: base de la prediccion en la vuelta (§8.4)
    req->setSrcX0(curPosition.x);
    req->setSrcY0(curPosition.y);
    req->setSrcSpeed0(currentSpeedMs());
    req->setSrcHeading0(currentHeading());
    req->setT0(simTime());
    req->setPriority(priority);
    // persistencia 0 (ablacion sin-DTN) => deadline 0 = sin custodia NI caducidad
    double persist = (priority == PRIO_HIGH ? tPersistHigh : tPersistLow);
    req->setDeadline(persist > 0 ? simTime() + persist : SIMTIME_ZERO);
    req->setTtl(carevTtlHops);
    req->setHopCount(0);
    req->setReqId((long)myId * 100000L + reqSeq++);
    req->appendPath(myId);
    req->setChannelNumber(cchChannel);
    if (knownRsuId != -1) {
        req->setTargetId(knownRsuId);
        req->setDestX(knownRsuPos.x);
        req->setDestY(knownRsuPos.y);
    }
    csrSent++;
    csrSentAt = simTime();
    lastReqPriority = priority;
    seenKeys.insert(dedupKey(MSG_CSR, req->getReqId()));

    EV << "[ALG1-REQ EV " << myId << "] HELP_REQUEST reqId=" << req->getReqId()
       << " prio=" << (priority == PRIO_HIGH ? "CRITICO" : "asistencia")
       << " SoC=" << req->getSoc() * 100 << "%  destino=RSU " << knownRsuId
       << " en (" << knownRsuPos.x << "," << knownRsuPos.y << ")"
       << "  deadline_DTN=" << req->getDeadline() << endl;

    // Sin ancla RSU o sin vecino que acerque -> el propio EV custodia (carry)
    if (knownRsuId == -1 || !forwardCarev(req)) tryCustody(req);
}

// ===========================================================================
// CARE-V Fase 5 — Alg. 1 (vuelta): ruta inversa + prediccion + DTN
// ===========================================================================

Coord EVChargingApp::predictedSrcPos(const EVChargingMsg* m) const
{
    // p_pred = p0 + v0*(now - t0) * u(rumbo0)   [coords canvas via Heading]
    double dt = (simTime() - m->getT0()).dbl();
    Coord delta = Heading(m->getSrcHeading0()).toCoord(m->getSrcSpeed0() * dt);
    return Coord(m->getSrcX0() + delta.x, m->getSrcY0() + delta.y);
}

bool EVChargingApp::forwardReply(EVChargingMsg* m)
{
    int target = (int)m->getTargetId();

    // 1) El EV destino es mi vecino: entrega directa
    if (nnt.SearchBeaconNodeID(target)) {
        if (debugProto)
            EV << "[ALG1-VUELTA EV " << myId << "] mecanismo=ENTREGA-DIRECTA -> EV "
               << target << endl;
        m->setNextHopId(target);
        populateWSM(m, target);
        sendDown(m);
        return true;
    }
    // 2) Ruta inversa: consumir el path como pila; saltar tramos rotos
    while (m->getPathArraySize() > 0) {
        long cand = m->getPath(m->getPathArraySize() - 1);
        m->setPathArraySize(m->getPathArraySize() - 1);
        if (cand == myId || cand == target) continue;
        if (nnt.SearchBeaconNodeID((int)cand)) {
            if (debugProto)
                EV << "[ALG1-VUELTA EV " << myId << "] mecanismo=RUTA-INVERSA -> relay "
                   << cand << " (era de la ida)" << endl;
            m->setNextHopId(cand);
            populateWSM(m, cand);
            sendDown(m);
            return true;
        }
        // el relay de la ida ya no es vecino: la ruta se rompio, seguir atras
    }
    // 3) Greedy predictivo hacia donde DEBERIA estar el EV ahora
    Coord pred = predictedSrcPos(m);
    if (debugProto)
        EV << "[ALG1-VUELTA EV " << myId << "] ruta inversa rota -> mecanismo="
           << "PREDICCION: EV " << target << " deberia estar en ("
           << pred.x << "," << pred.y << ")" << endl;
    m->setDestX(pred.x);
    m->setDestY(pred.y);
    int nh = chooseNextHop(m);
    if (nh >= 0) {
        m->setNextHopId(nh);
        populateWSM(m, nh);
        sendDown(m);
        return true;
    }
    if (debugProto)
        EV << "[ALG1-VUELTA EV " << myId << "] mecanismo=CUSTODIA-DTN (sin salto)" << endl;
    return false;                            // 4) custodia DTN (caller)
}

void EVChargingApp::relayReply(EVChargingMsg* msg)
{
    long key = dedupKey(msg->getMsgType(), msg->getReqId());
    if (seenKeys.count(key)) return;
    seenKeys.insert(key);
    if (msg->getDeadline() > SIMTIME_ZERO && simTime() >= msg->getDeadline()) return;

    EVChargingMsg* fwd = msg->dup();
    fwd->setHopCount(msg->getHopCount() + 1);
    recoRelayed++;
    if (!forwardReply(fwd)) tryCustody(fwd);
}

void EVChargingApp::relayTowardRsu(EVChargingMsg* msg)
{
    if ((int)msg->getSenderId() == (int)myId) return;      // mi propio mensaje
    if (debugCarev && msg->getMsgType() == MSG_ARRIVAL)
        EV << "[EV " << myId << "] recibi ARRIVAL de EV " << msg->getSenderId()
           << " ttl=" << msg->getTtl() << endl;
    long key = dedupKey(msg->getMsgType(), msg->getReqId());
    if (seenKeys.count(key)) return;
    seenKeys.insert(key);
    if (msg->getDeadline() > SIMTIME_ZERO && simTime() >= msg->getDeadline()) return;

    EVChargingMsg* fwd = msg->dup();
    fwd->setHopCount(msg->getHopCount() + 1);
    fwd->setTtl(msg->getTtl() - 1);
    fwd->appendPath(myId);
    if (fwd->getTtl() <= 0 && !nnt.Search_RSU_NNT()) {
        if (fwd->getPriority() == PRIO_HIGH) tryCustody(fwd);
        else delete fwd;
        return;
    }
    helpForwarded++;
    if (!forwardCarev(fwd)) tryCustody(fwd);
}

void EVChargingApp::sendToRsuCarev(int msgType)
{
    EVChargingMsg* m = new EVChargingMsg(msgType == MSG_CONFIRM ? "Ack" : "Arrival");
    m->setMsgType(msgType);
    m->setSenderId(myId);
    m->setSenderRole(0);
    m->setTargetId(knownRsuId);
    m->setStationId(assignedStation.c_str());
    m->setSlotId(assignedSlot.c_str());
    m->setSoc(readSoC() / 100.0);          // base del ETF en el ARRIVAL
    m->setDestX(knownRsuPos.x);
    m->setDestY(knownRsuPos.y);
    // El ARRIVAL activa el ETF y evita el no-show: merece la persistencia larga
    double persist = (msgType == MSG_ARRIVAL ? tPersistHigh : tPersistLow);
    m->setDeadline(persist > 0 ? simTime() + persist : SIMTIME_ZERO);
    m->setTtl(carevTtlHops);
    m->setReqId((long)myId * 100000L + reqSeq++);
    m->appendPath(myId);
    m->setChannelNumber(schChannel);
    seenKeys.insert(dedupKey(msgType, m->getReqId()));
    if (msgType == MSG_CONFIRM) ackSent++;
    else arrivalSent++;
    if (!forwardCarev(m)) tryCustody(m);
}

void EVChargingApp::sendBSM()
{
    EVChargingMsg* bsm = new EVChargingMsg("evBsm");
    bsm->setMsgType(MSG_BSM);
    bsm->setSenderId(myId);
    bsm->setSenderRole(0);                 // vehiculo
    bsm->setPosX(curPosition.x);
    bsm->setPosY(curPosition.y);
    bsm->setSpeed(currentSpeedMs());
    bsm->setHeading(currentHeading());
    bsm->setSoc(readSoC() / 100.0);        // el receptor deriva la clase
    // Difundir el ancla RSU: asi los EVs lejanos aprenden a donde enrutar
    if (knownRsuId != -1) {
        bsm->setAnchorRsuId(knownRsuId);
        bsm->setAnchorRsuX(knownRsuPos.x);
        bsm->setAnchorRsuY(knownRsuPos.y);
    }
    bsm->setChannelNumber(cchChannel);     // CCH, broadcast 1 salto (NO se reenvia)
    populateWSM(bsm);
    sendDown(bsm);
    bsmSent++;                             // el overhead de beaconing SE reporta
    // BEACON — contenido que viaja (quien / donde / rumbo / bateria)
    if (debugProto)
        EV << "[BEACON EV " << myId << "] pos=(" << curPosition.x << ","
           << curPosition.y << ") v=" << currentSpeedMs() << " rumbo="
           << currentHeading() << " rad  SoC=" << readSoC() << "%"
           << (knownRsuId != -1 ? "  (re-anuncia RSU)" : "") << endl;
}

double EVChargingApp::readSoC()
{
    // Detectar UNA sola vez si el vehiculo tiene battery device, con la query
    // "has.battery.device" que responde true/false SIN lanzar error TraCI.
    // (Consultar directamente la bateria de un vehiculo de combustion lanza
    // cRuntimeError; con debug-on-errors=true Qtenv aborta en el throw aunque
    // el catch lo atrape.)
    if (batteryStatus == -1) {
        try {
            std::string has;
            traciVehicle->getParameter("has.battery.device", has);
            batteryStatus = (has == "true") ? 1 : 0;
        } catch (...) {
            batteryStatus = 0;
        }
    }
    if (batteryStatus == 0) return 100.0;   // combustion/bus/moto: solo relay

    try {
        std::string actual;
        traciVehicle->getParameter("device.battery.actualBatteryCapacity", actual);
        double a = std::atof(actual.c_str());
        if (maxCapWh < 0) {
            std::string maxcap;   // la capacidad maxima no cambia: cachear
            traciVehicle->getParameter("device.battery.maximumBatteryCapacity", maxcap);
            maxCapWh = std::atof(maxcap.c_str());
        }
        if (maxCapWh > 0) return (a / maxCapWh) * 100.0;   // en %
    } catch (...) {
    }
    return 100.0;
}

void EVChargingApp::handlePositionUpdate(cObject* obj)
{
    DemoBaseApplLayer::handlePositionUpdate(obj);

    double soc = readSoC();

    if (strategy == CAREV) {
        int cls = socClassOf(soc);
        if (!chargingRequested && cls >= 1 && simTime() >= nextRetryAt) {
            chargingRequested = true;
            sendHelpRequest(cls == 2 ? PRIO_HIGH : PRIO_LOW);
        } else if (chargingRequested && !replyReceived && cls == 2 &&
                   lastReqPriority == PRIO_LOW) {
            // Escalada ASSIST -> CRITICAL: nueva solicitud con prioridad alta
            sendHelpRequest(PRIO_HIGH);
        }
        // Fase 6: al llegar a la estacion asignada, notificar ARRIVAL
        // (activa OCCUPIED y el ETF en el RSU). Deteccion primaria por EDGE
        // (inmune a sistemas de coordenadas); proximidad como respaldo.
        if (replyReceived && !arrived) {
            bool onEdge = false;
            try {
                onEdge = !assignedEdge.empty() &&
                         mobility->getRoadId() == assignedEdge;
            } catch (...) {
            }
            bool nearStation = assignedX >= 0 &&
                curPosition.distance(Coord(assignedX, assignedY)) < 60.0;
            if (onEdge || nearStation) {
                arrived = true;
                sendToRsuCarev(MSG_ARRIVAL);
                nextArrivalRetry = simTime() + 5;
                EV << "[EV " << myId << "] llegue a " << assignedStation
                   << " (edge=" << onEdge << ") -> ARRIVAL" << endl;
            }
        }
        // Retransmision ciega del ARRIVAL (sin ack de vuelta): el mensaje
        // viaja multi-salto desde la estacion y perderlo causa un falso
        // no-show. El EV ya esta detenido cargando, puede insistir.
        if (arrived && arrivalRetries < 5 && simTime() >= nextArrivalRetry) {
            arrivalRetries++;
            nextArrivalRetry = simTime() + 10;
            sendToRsuCarev(MSG_ARRIVAL);
        }
        flushCustody();   // el movimiento propio tambien abre oportunidades DTN
        return;
    }

    // Detectar umbral de carga y emitir el CSR una unica vez (baselines)
    if (soc < socThreshold && !chargingRequested) {
        chargingRequested = true;
        csrSentAt = simTime();
        sendCSR();
    }
}

void EVChargingApp::sendCSR()
{
    EVChargingMsg* csr = new EVChargingMsg("CSR");
    csr->setMsgType(MSG_CSR);
    csr->setSenderId(myId);
    csr->setSoc(readSoC() / 100.0);          // [0..1]
    csr->setPosX(curPosition.x);
    csr->setPosY(curPosition.y);
    csr->setSpeed(traciVehicle->getSpeed());
    csr->setChannelNumber(cchChannel);        // CCH
    csr->setTtl(csrTtl);
    csr->setHopCount(0);

    if (strategy == FLOODING) {
        // Broadcast por CCH: lo reciben y retransmiten todos hasta agotar TTL
        populateWSM(csr);                     // recipient = broadcast por defecto
        EV << "[EV " << myId << "] CSR FLOODING (broadcast, TTL=" << csrTtl
           << ")  SoC=" << csr->getSoc() * 100 << "%" << endl;
    } else {
        // Unicast al RSU conocido; si aun no se oye ninguno, broadcast de fallback
        if (knownRsuId != -1) {
            populateWSM(csr, knownRsuId);
            EV << "[EV " << myId << "] CSR UNICAST -> RSU " << knownRsuId
               << "  SoC=" << csr->getSoc() * 100 << "%" << endl;
        } else {
            populateWSM(csr);
            EV << "[EV " << myId << "] CSR UNICAST sin RSU conocido -> broadcast"
               << endl;
        }
    }
    csrSent++;
    sendDown(csr);
}

void EVChargingApp::onWSM(BaseFrame1609_4* frame)
{
    EVChargingMsg* msg = dynamic_cast<EVChargingMsg*>(frame);
    if (!msg) { DemoBaseApplLayer::onWSM(frame); return; }

    switch (msg->getMsgType()) {

    case MSG_BSM: {
        if (msg->getSenderId() == myId) break;

        // Aprender el id del RSU SOLO de beacons de RSU (antes cualquier BSM
        // pisaba knownRsuId; con BSM vehiculares eso rompia el modo unicast)
        if (msg->getSenderRole() == 1) {
            knownRsuId = (int)msg->getSenderId();
            knownRsuPos = Coord(msg->getPosX(), msg->getPosY());
        }
        else if (knownRsuId == -1 && msg->getAnchorRsuId() != -1) {
            // Ancla re-anunciada por otro vehiculo (difusion del WSA)
            knownRsuId = (int)msg->getAnchorRsuId();
            knownRsuPos = Coord(msg->getAnchorRsuX(), msg->getAnchorRsuY());
        }

        // CARE-V: mantener la NNT con la cinematica del vecino
        if (sendEvBsm) {
            nnt.PurgeBeacons(nntPurgeTtl());
            // Heading::toCoord da el vector en coords del canvas (y apunta al
            // SUR): imprescindible para que LET/prediccion sean coherentes
            Coord vel = Heading(msg->getHeading()).toCoord(msg->getSpeed());
            nnt.UpsertKinematic(msg->getSenderRole() == 1 ? "rsu" : "vehicle",
                                (int)msg->getSenderId(), simTime().dbl(),
                                Coord(msg->getPosX(), msg->getPosY()),
                                vel.x, vel.y, msg->getHeading(),
                                socClassOf(msg->getSoc() * 100.0));
            if (debugNnt) nnt.PrintBeacons(myId, "EVAPP");
            // Un vecindario nuevo es la oportunidad natural de reintento DTN
            flushCustody();
        }
        break;
    }

    case MSG_CSR: {
        // CARE-V: relay dirigido con dedup, anti-loop, TTL y custodia
        if (strategy == CAREV) {
            relayTowardRsu(msg);
            break;
        }

        // Reenvio para FLOODING / multihop: decrementa TTL y retransmite
        if (strategy == FLOODING && msg->getTtl() > 1 &&
            msg->getSenderId() != myId) {
            EVChargingMsg* relay = msg->dup();
            relay->setTtl(msg->getTtl() - 1);
            relay->setHopCount(msg->getHopCount() + 1);
            populateWSM(relay);
            sendDown(relay);
            csrRelayed++;
        }
        break;
    }

    case MSG_CONFIRM:
    case MSG_ARRIVAL: {
        // CARE-V: los ACK/ARRIVAL ajenos tambien se encaminan hacia el RSU
        if (strategy == CAREV && (int)msg->getTargetId() != (int)myId)
            relayTowardRsu(msg);
        break;
    }

    case MSG_CSREPLY: {
        // CARE-V: si no soy el destino, soy relay de la vuelta
        if (strategy == CAREV && (int)msg->getTargetId() != (int)myId) {
            relayReply(msg);
            break;
        }
        // Solo el EV destinatario procesa la asignacion
        if ((int)msg->getTargetId() != (int)myId || replyReceived) break;
        replyReceived = true;
        assignedStation = msg->getStationId();
        assignedSlot    = msg->getSlotId();
        assignedEdge    = msg->getStationEdge();
        assignedX       = msg->getStationX();
        assignedY       = msg->getStationY();
        // Latencia de RED por mensaje (t0 viaja en la respuesta). Para los
        // servidos desde la cola el RSU re-estampa t0 al servir: asi la espera
        // de admision no contamina la latencia de red.
        simtime_t latency = (strategy == CAREV && msg->getT0() > SIMTIME_ZERO)
                                ? simTime() - msg->getT0()
                                : simTime() - csrSentAt;
        latencySum += latency.dbl();
        latencyCount++;
        // LAT-SAMPLE: linea parseable para graficar latencia vs tiempo de sim
        // (verificar la hipotesis: la latencia baja al inyectarse mas autos)
        EV << "LAT-SAMPLE t=" << simTime().dbl() << " ev=" << myId
           << " hops=" << msg->getHopCount()
           << " lat_ms=" << (latency.dbl() * 1000.0)
           << " nnt=" << nnt.CounterBeacons() << endl;
        EV << "[EV " << myId << "] CSReply recibido: " << assignedSlot
           << "  costo=" << msg->getCost()
           << "  hops=" << msg->getHopCount()
           << "  latencia=" << latency * 1000 << " ms" << endl;

        // Confirmar la reserva y redirigir el vehiculo via TraCI
        if (strategy == CAREV) sendToRsuCarev(MSG_CONFIRM); // ACK multi-salto
        else sendOnSch(MSG_CONFIRM);                        // baseline: 1 salto
        try {
            // Fase 6: conducir al EDGE real de la estacion (con "CS1" el
            // changeTarget fallaba en silencio y el EV nunca llegaba)
            if (!assignedEdge.empty()) {
                traciVehicle->changeTarget(assignedEdge);
                // DETENERSE a cargar (30 min): sin esto SUMO elimina al
                // vehiculo al llegar al final de su ruta y el modulo muere
                // con la custodia DTN y los reintentos de ARRIVAL dentro
                traciVehicle->stopAt(assignedEdge, 60.0, 0, 100.0, SimTime(1800));
            } else {
                traciVehicle->changeTarget(msg->getStationId());
            }
        } catch (...) {
        }
        break;
    }

    case MSG_REJECT: {
        // CARE-V: si no soy el destino, soy relay de la vuelta
        if (strategy == CAREV && (int)msg->getTargetId() != (int)myId) {
            relayReply(msg);
            break;
        }
        if ((int)msg->getTargetId() == (int)myId) {
            chargingRequested = false;
            // CARE-V: backoff ADAPTATIVO — reintentar al 10% de la espera
            // estimada que sugiere el RSU (acotado). Con backoff fijo de 10s
            // y estaciones llenas ~50 min se midieron 214 REJECTs en 400s.
            if (strategy == CAREV) {
                double backoff = std::max(rejectBackoff,
                                          std::min(msg->getWaitEst() * 0.1, 300.0));
                nextRetryAt = simTime() + backoff;
                EV << "[EV " << myId << "] REJECT: sugerencia "
                   << msg->getStationId() << " espera ~" << msg->getWaitEst()
                   << " s; reintento en " << backoff << " s" << endl;
            } else {
                EV << "[EV " << myId << "] CSReply=REJECT: reintentara mas tarde"
                   << endl;
            }
        }
        break;
    }

    default:
        break;
    }
}

void EVChargingApp::sendOnSch(int msgType)
{
    EVChargingMsg* m = new EVChargingMsg(msgType == MSG_CONFIRM ? "Confirm" : "Arrival");
    m->setMsgType(msgType);
    m->setSenderId(myId);
    m->setTargetId(knownRsuId);
    m->setStationId(assignedStation.c_str());
    m->setSlotId(assignedSlot.c_str());
    m->setChannelNumber(schChannel);     // SCH (canal 180)
    populateWSM(m, knownRsuId != -1 ? knownRsuId : LAddress::L2BROADCAST());
    sendDown(m);
}

void EVChargingApp::onWSA(DemoServiceAdvertisment* wsa)
{
    // Cambiar al SCH anunciado por la RSU para el servicio de carga
    mac->changeServiceChannel(static_cast<Channel>(wsa->getTargetChannel()));
}

void EVChargingApp::handleSelfMsg(cMessage* msg)
{
    if (msg == bsmTimer) {
        sendBSM();
        double T = nextBeaconInterval();
        if (debugCarev)
            EV << "[EV " << myId << "] BSM-T v=" << currentSpeedMs()
               << " m/s  N=" << nnt.CounterBeacons() << "  T=" << T << " s" << endl;
        scheduleAt(simTime() + T, bsmTimer);
        return;
    }
    DemoBaseApplLayer::handleSelfMsg(msg);
}

void EVChargingApp::finish()
{
    if (bsmTimer) {
        cancelAndDelete(bsmTimer);
        bsmTimer = nullptr;
    }
    // Mensajes aun en custodia al terminar: cuentan como expirados
    for (auto& item : custody) {
        custodyExpired++;
        delete item.msg;
    }
    custody.clear();

    DemoBaseApplLayer::finish();
    recordScalar("csrSent", csrSent);
    recordScalar("csrRelayed", csrRelayed);
    recordScalar("latencySum", latencySum);
    recordScalar("latencyCount", latencyCount);
    recordScalar("helpForwarded", helpForwarded);
    recordScalar("recoRelayed", recoRelayed);
    recordScalar("ackSent", ackSent);
    recordScalar("arrivalSent", arrivalSent);
    recordScalar("bsmSent", bsmSent);
    recordScalar("custodyStored", custodyStored);
    recordScalar("custodyDelivered", custodyDelivered);
    recordScalar("custodyExpired", custodyExpired);
    recordScalar("custodyTimeSum", custodyTimeSum);
}
