//
// EVChargingApp.ned — Aplicacion de carga del EV (Parte 3, Listing 1.10)
//
package org.car2x.veins.modules.application.traci;

import org.car2x.veins.modules.application.ieee80211p.DemoBaseApplLayer;

simple EVChargingApp extends DemoBaseApplLayer
{
    parameters:
        @class(veins::EVChargingApp);
        @display("i=block/app2");

        double socThreshold = default(50.0);     // Umbral de carga [%]
        int    cchChannel   = default(178);      // CCH de control
        int    schChannel   = default(180);      // SCH de servicio de carga
        int    csrTtl       = default(3);        // TTL para flooding/multihop
        string commStrategy = default("flooding"); // "flooding" | "unicast" | "carev"

        // ---- CARE-V: BSM vehicular y tabla de vecinos (NNT) ----
        bool   sendEvBsm = default(false);       // BSM del EV (activar en Config CAREV)
        double evBeaconInterval @unit(s) = default(1s); // intervalo BSM fijo (si no adaptativo)

        // ---- CARE-V: beaconing adaptativo  T = clamp(Tmin, Tmax, K/(v+eps)) ----
        bool   adaptiveBeaconing = default(true); // solo aplica si sendEvBsm
        double beaconTmin @unit(s) = default(0.2s);
        double beaconTmax @unit(s) = default(2.0s);
        double beaconK = default(7.5);            // centro (~3 m/s)->2s, avenida (~15 m/s)->0.5s
        int    densityNmax = default(25);         // vecinos > Nmax -> duplicar T (freno DCC)
        double nntPurgeFactor = default(2.5);    // TTL de purga = factor * intervalo
        double socAssistThreshold   = default(40.0); // [%] SoC <= -> ASSIST
        double socCriticalThreshold = default(15.0); // [%] SoC <= -> CRITICAL
        bool   debugNnt = default(false);        // volcar la NNT completa por BSM (MUY verboso)
        bool   debugCarev = default(true);       // eventos del protocolo (custodia, BSM-T)
        bool   debugProto = default(false);      // DEMOSTRACION: desglose F(j), contenido beacon,
                                                 // relays, recepciones (verboso; activar en demo)

        // ---- CARE-V: routing greedy-predictivo + DTN (Fase 4) ----
        double tPersistLow @unit(s)  = default(12s); // persistencia DTN prioridad baja
        double tPersistHigh @unit(s) = default(30s); // persistencia DTN prioridad alta
        int    carevTtlHops = default(8);            // limite de saltos por solicitud
        double carevRange @unit(m) = default(300m);  // alcance radio (normaliza LET/progreso)
        double rejectBackoff @unit(s) = default(10s); // espera tras REJECT antes de reintentar

        // ---- Pesos de F(j) (analisis de sensibilidad; defaults = diseno 8.2) ----
        double fWprog  = default(0.45);   // peso del progreso hacia el destino
        double fWlet   = default(0.30);   // peso de la vida del enlace (LET)
        double fWalign = default(0.20);   // peso de la alineacion de rumbo
        double fWpenal = default(0.05);   // penalizacion por SoC bajo del relay
}
