//
// ChargingScenario.ned — Escenario Veins para el servicio de carga de EVs (Parte 3)
//
// Identico a RSUExampleScenario pero con UNA RSU activa (rsu[1] = vector de
// tamano 1). La RSU corre el modulo RSUChargingManager y los vehiculos
// (creados via TraCI) corren EVChargingApp.
//
import org.car2x.veins.nodes.RSU;
import org.car2x.veins.nodes.Scenario;

network ChargingScenario extends Scenario
{
    submodules:
        rsu[1]: RSU {
            @display("p=150,140;i=veins/sign/yellowdiamond;is=vs");
        }
}
