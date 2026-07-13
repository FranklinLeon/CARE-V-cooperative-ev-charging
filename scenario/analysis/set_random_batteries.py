#!/usr/bin/env python3
"""
Asigna una capacidad inicial de batería aleatoria (15%-85% del máximo)
a cada vehículo de tipo 'veh_electrico' en rutas.rou.xml.
"""

import xml.etree.ElementTree as ET
import random
import sys
import os

ROUTE_FILE = os.path.join(os.path.dirname(__file__), "rutas.rou.xml")
MAX_BATTERY = 35000   # Wh — debe coincidir con maximumBatteryCapacity en el vType
MIN_PCT = 0.04
MAX_PCT = 0.8
TARGET_TYPE = "veh_electrico"
PARAM_KEY = "actualBatteryCapacity"

ET.register_namespace("xsi", "http://www.w3.org/2001/XMLSchema-instance")

tree = ET.parse(ROUTE_FILE)
root = tree.getroot()

modified = 0
for vehicle in root.findall("vehicle"):
    if vehicle.get("type") != TARGET_TYPE:
        continue

    initial_charge = round(random.uniform(MIN_PCT, MAX_PCT) * MAX_BATTERY, 1)

    # Actualizar si ya existe el param, si no añadirlo
    existing = next(
        (p for p in vehicle.findall("param") if p.get("key") == PARAM_KEY), None
    )
    if existing is not None:
        existing.set("value", str(initial_charge))
    else:
        param = ET.SubElement(vehicle, "param")
        param.set("key", PARAM_KEY)
        param.set("value", str(initial_charge))

    pct = initial_charge / MAX_BATTERY * 100
    print(f"  vehicle id={vehicle.get('id'):>4}  {PARAM_KEY}={initial_charge:>8.1f} Wh  ({pct:.1f}%)")
    modified += 1

ET.indent(tree, space="    ")
tree.write(ROUTE_FILE, xml_declaration=True, encoding="UTF-8")
print(f"\n{modified} vehículos eléctricos actualizados en {ROUTE_FILE}")
