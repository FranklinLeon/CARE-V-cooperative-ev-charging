//
// RSUChargingManager.ned — Gestor RSU del servicio de carga (Parte 3, Listing 1.10)
//
package org.car2x.veins.modules.application.traci;

import org.car2x.veins.modules.application.ieee80211p.DemoBaseApplLayer;

simple RSUChargingManager extends DemoBaseApplLayer
{
    parameters:
        @class(veins::RSUChargingManager);
        @display("i=block/app2");

        // Estaciones y slots
        string station1Id = default("CS1");
        string station2Id = default("CS2");
        int    totalSlots = default(3);          // slots por estacion (A, B, C)
        // beaconInterval se hereda de DemoBaseApplLayer (anuncio de servicio del RSU)

        // Coordenadas fisicas de las estaciones (= slot_manager.STATIONS)
        double station1X = default(1124.0);
        double station1Y = default(1589.0);
        double station2X = default(2490.0);
        double station2Y = default(3064.0);

        // Pesos de la funcion de costo C(i,j) (Fase 6: + balance)
        double alpha  = default(0.40);           // peso distancia/ETA
        double beta   = default(0.30);           // peso tiempo de espera (ETF)
        double gamma  = default(0.20);           // peso urgencia (SoC)
        double deltaW = default(0.10);           // peso balance entre estaciones

        // Escalas de normalizacion
        double distScale      = default(5000.0); // m
        double waitScale      = default(2700.0); // s
        double avgServiceTime = default(2700.0); // s

        // ---- CARE-V: NNT del RSU ----
        double nntPurgeTtl @unit(s) = default(5s);   // expira vecinos sin BSM (2.5 x Tmax adaptativo)
        bool   debugNnt = default(false);
        bool   debugProto = default(false);          // DEMOSTRACION: desglose C(i,j), decisiones

        // ---- CARE-V: vuelta RSU->EV (Fase 5) ----
        double replyPersistLow @unit(s)  = default(12s); // persistencia DTN de la respuesta
        double replyPersistHigh @unit(s) = default(30s); // (prioridad alta = critico)
        double carevRange @unit(m) = default(300m);      // alcance radio (LET/progreso)
        // Pesos de F(j) de la vuelta (analisis de sensibilidad; sin penal)
        double fWprog  = default(0.45);
        double fWlet   = default(0.30);
        double fWalign = default(0.20);

        // ---- CARE-V: Alg. 2 — ETF, alcance, expiracion, cola (Fase 6) ----
        double targetSoc = default(0.85);            // SoC objetivo de carga
        double slotPowerW = default(22000);          // 22 kW por slot
        double batteryCapWh = default(35000);        // capacidad EV [Wh]
        double consumptionWhPerKm = default(128);    // consumo medido (Parte 2)
        double rangeSafety = default(0.8);           // factor de seguridad del alcance
        double reserveMargin @unit(s) = default(120s); // margen sobre el ETA para no-show
        double speedAssumed = default(5.0);          // [m/s] velocidad urbana efectiva
                                                     // (con semaforos; 8 era optimista)
        string station1Edge = default("345839560#0"); // edge SUMO de CS1
        string station2Edge = default("-38626612#0"); // edge SUMO de CS2
}
