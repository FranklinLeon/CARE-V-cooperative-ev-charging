//
// EVChargingMsg.msg — Mensajes WAVE para el servicio de carga de EVs (CARE-V)
//
// Un unico tipo de paquete que, segun el campo `msgType`, representa:
//   CSR      = HELP_REQUEST             EV -> RSU   por CCH (canal 178)
//   CSReply  = CHARGING_RECOMMENDATION  RSU -> EV   por CCH (canal 178)
//   CONFIRM  = ACK (consolida reserva)  EV -> RSU   por SCH (canal 180)
//   ROUTE    (RouteMsg)                 RSU -> EV   por SCH (canal 180)
//   ARRIVAL  (ArrivalNotif)             EV -> RSU   por SCH (canal 180)
//   BSM      (beacon de seguridad)      broadcast   por CCH
//
// CARE-V anade: cinematica del origen (prediccion en la vuelta), breadcrumb
// path[] (ruta inversa), deadline (persistencia DTN), priority y reqId (dedup).
//
import veins.base.utils.Coord;
import veins.modules.messages.BaseFrame1609_4;
import veins.base.utils.SimpleAddress;

namespace veins;

enum EVMsgType
{
    MSG_BSM     = 0;   // Basic Safety Message (beacon periodico)
    MSG_CSR     = 1;   // HELP_REQUEST (Charging Service Request)      EV  -> RSU
    MSG_CSREPLY = 2;   // CHARGING_RECOMMENDATION (estacion+slot)      RSU -> EV
    MSG_CONFIRM = 3;   // ACK: confirma recepcion y consolida reserva  EV  -> RSU
    MSG_ROUTE   = 4;   // Coordenadas de la estacion asignada (SCH)
    MSG_ARRIVAL = 5;   // Notificacion de llegada -> activa el slot (SCH)
    MSG_REJECT  = 6;   // Sin slots disponibles (+ sugerencia)
}

// Prioridad de la solicitud (estado energetico del EV)
enum EVPriority
{
    PRIO_LOW  = 0;     // ASSIST:   15% < SoC <= 40%
    PRIO_HIGH = 1;     // CRITICAL: SoC <= 15%
}

packet EVChargingMsg extends BaseFrame1609_4
{
    int msgType = MSG_BSM;                 // ver enum EVMsgType
    LAddress::L2Type senderId = -1;        // id del emisor (EV o RSU)
    LAddress::L2Type targetId = -1;        // destinatario logico (para CSReply/ROUTE)
    int senderRole = 0;                    // 0=vehiculo, 1=RSU (NNT y descubrimiento)

    double soc = 1.0;                       // estado de carga del EV [0..1]
    double posX = 0;                        // posicion del EV
    double posY = 0;
    double speed = 0;
    double heading = 0;                     // rumbo del emisor [rad] (para LET/align)

    // ---- CARE-V: cinematica del ORIGEN al crear el mensaje ----
    // Permite predecir la posicion del EV en la vuelta:
    //   p_pred = (srcX0,srcY0) + srcSpeed0*(now-t0)*u(srcHeading0)
    double srcX0 = 0;
    double srcY0 = 0;
    double srcSpeed0 = 0;
    double srcHeading0 = 0;
    simtime_t t0 = 0;                       // instante de creacion de la solicitud

    // ---- CARE-V: difusion del ancla RSU en BSM vehiculares ----
    // El WSA del RSU solo alcanza 1 salto; los vehiculos que conocen al RSU
    // re-anuncian su id+posicion en sus BSM para que el ancla se difunda.
    long anchorRsuId = -1;
    double anchorRsuX = 0;
    double anchorRsuY = 0;

    // ---- CARE-V: routing dirigido + DTN ----
    double destX = 0;                       // destino geografico del routing
    double destY = 0;                       //   (RSU en la ida, EV predicho en la vuelta)
    long path[];                            // breadcrumb de MACs recorridas (ruta inversa)
    simtime_t deadline = 0;                 // t0 + T_persist: caducidad DTN (0 = sin DTN)
    int priority = 0;                       // ver enum EVPriority
    long reqId = -1;                        // id unico de solicitud (dedup / anti-loop)
    long nextHopId = -1;                    // MAC del siguiente salto elegido (documental)

    string stationId;                       // estacion asignada (CS1/CS2)
    string slotId;                          // slot asignado (CS1_SlotA, ...)
    string stationEdge;                     // edge SUMO de la estacion (changeTarget real)
    double stationX = 0;                    // coordenadas de la estacion (ROUTE)
    double stationY = 0;
    double cost = 0;                        // costo C(i,j) de la asignacion
    double waitEst = 0;                     // espera estimada [s] (RECOMMENDATION/REJECT-sugerencia)

    int channelNumber = 178;                // CCH=178 / SCH=180 (documental)
    int ttl = 3;                            // saltos restantes (flooding/multihop)
    int hopCount = 0;                       // saltos recorridos (overhead/latencia)
}
