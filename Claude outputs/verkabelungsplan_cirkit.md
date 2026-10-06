# Verkabelungsplan für Cirkit Designer

Alle 12 Bauteile stehen schon auf dem Canvas (ESP8266 NodeMCU, ESP32-CAM, 2× PCF8574, 4× HC-SR04, 4×4 Keypad, aktiver Buzzer, 2× Pushbutton, 8× Resistor). Automatisches Verkabeln per Browser-Steuerung hat sich als zu unzuverlässig erwiesen (Pins lassen sich nur bei starkem Zoom lesen, und das Ziehen von Drähten hat nicht zuverlässig funktioniert) – hier ist stattdessen die vollständige Liste aller Pin-zu-Pin-Verbindungen zum selbst Nachziehen.

Tipp: In Cirkit Designer musst du zum Pin ziehen, bis er sich blau einfärbt (Tooltip zeigt den Pin-Namen, z. B. „D1"), dann von dort zum Zielpin ziehen. Bei mehreren Empfängern (z. B. TRIG an alle 4 Sensoren, oder das I2C-Bus) einfach mehrere einzelne Drähte vom selben Quellpin ziehen – das ist elektrisch gleichwertig zu einer Busleitung.

---

## 1. I2C-Bus (NodeMCU ↔ beide PCF8574)

| Von (NodeMCU) | Nach |
|---|---|
| D1 (SDA) | PCF8574 #1 – SDA |
| D1 (SDA) | PCF8574 #2 – SDA |
| D2 (SCL) | PCF8574 #1 – SCL |
| D2 (SCL) | PCF8574 #2 – SCL |

## 2. Stromversorgung

| Von (NodeMCU) | Nach |
|---|---|
| 3V3 | PCF8574 #1 – VCC |
| 3V3 | PCF8574 #2 – VCC |
| 3V3 | Buzzer „+" (mittlerer Pin) |
| VIN (5V) | HC-SR04 #1 – Vcc |
| VIN (5V) | HC-SR04 #2 – Vcc |
| VIN (5V) | HC-SR04 #3 – Vcc |
| VIN (5V) | HC-SR04 #4 – Vcc |

## 3. Masse (GND) – alles gemeinsam

Jede GND-Leitung unten muss auf eine gemeinsame Masse. Am einfachsten: von einem NodeMCU-GND-Pin einen Draht zu jedem der folgenden Ziele.

| Von (NodeMCU) | Nach |
|---|---|
| GND | PCF8574 #1 – GND |
| GND | PCF8574 #2 – GND |
| GND | Buzzer „−" |
| GND | HC-SR04 #1 – Gnd |
| GND | HC-SR04 #2 – Gnd |
| GND | HC-SR04 #3 – Gnd |
| GND | HC-SR04 #4 – Gnd |
| GND | Innentaster (ein Bein) |
| GND | jeweils das untere Ende jedes 2 kΩ-Widerstands (4×, siehe Abschnitt 5) |
| GND | ESP32-CAM – GND |
| GND | Klingelknopf (ein Bein) |

## 4. Expander #1 (0x20) – Tastenfeld

| PCF8574 #1 | Keypad |
|---|---|
| P0 | Zeile 1 |
| P1 | Zeile 2 |
| P2 | Zeile 3 |
| P3 | Zeile 4 |
| P4 | Spalte 1 |
| P5 | Spalte 2 |
| P6 | Spalte 3 |
| P7 | Spalte 4 |

(Falls die Tasten später falsch reagieren: Zeilen/Spalten im Sketch tauschen, nicht die Verkabelung ändern.)

## 5. Expander #2 (0x21) – Innentaster

| PCF8574 #2 | Ziel |
|---|---|
| P1 | Innentaster (anderes Bein, das nicht an GND hängt) |

P0 bleibt frei (der Buzzer hängt in dieser Version **nicht** mehr am Expander, siehe Abschnitt 6).

## 6. Buzzer (direkt am NodeMCU, nicht am Expander)

| Buzzer-Pin | Ziel |
|---|---|
| „+" (Mitte) | NodeMCU 3V3 |
| „−" | NodeMCU GND |
| „S" | NodeMCU RX (GPIO3) |

Wichtig: Dieser Draht (S → RX) muss beim Flashen des Hauptknotens **abgesteckt** werden, sonst schlägt der Upload fehl.

## 7. HC-SR04 Sensoren (alle 4 identisch aufgebaut)

TRIG ist bei allen vier Sensoren gemeinsam an D8 angeschlossen. Jeder ECHO-Pin läuft über einen eigenen Spannungsteiler (1 kΩ + 2 kΩ) auf den jeweiligen NodeMCU-Pin.

| Sensor | Echo-Pin am NodeMCU |
|---|---|
| HC-SR04 #1 | D5 |
| HC-SR04 #2 | D6 |
| HC-SR04 #3 | D7 |
| HC-SR04 #4 | D0 |

**Pro Sensor (4× wiederholen):**

| Von | Nach |
|---|---|
| NodeMCU D8 (TRIG, gemeinsam) | HC-SR04 – Trig |
| HC-SR04 – Echo | Resistor A – Bein 1 (1 kΩ) |
| Resistor A – Bein 2 (1 kΩ) | NodeMCU Echo-Pin (D5/D6/D7/D0, siehe Tabelle) **und gleichzeitig** Resistor B – Bein 1 (2 kΩ) |
| Resistor B – Bein 2 (2 kΩ) | GND |

Das ist der Spannungsteiler: Echo (5 V) → 1 kΩ → Abgriffspunkt (≈3,3 V, geht zum NodeMCU) → 2 kΩ → GND.

## 8. Verbindung der beiden Boards (UART-Link, gekreuzt)

| NodeMCU | ESP32-CAM |
|---|---|
| D3 (GPIO0, RX) | ESP32-CAM GPIO14 (TX) |
| D4 (GPIO2, TX) | ESP32-CAM GPIO13 (RX) |
| GND | ESP32-CAM GND (bereits in Abschnitt 3 gelistet) |

Wichtig: D3 ist auch die FLASH-Taste – diesen Draht beim Programmieren des Hauptknotens abstecken.

## 9. Klingelknopf (am ESP32-CAM)

| Klingelknopf-Pin | Ziel |
|---|---|
| Bein 1 | ESP32-CAM GPIO15 |
| Bein 2 | GND (gemeinsame Masse, siehe Abschnitt 3) |

## 10. Innentaster (am Expander #2)

| Innentaster-Pin | Ziel |
|---|---|
| Bein 1 | PCF8574 #2 – P1 |
| Bein 2 | GND (gemeinsame Masse) |

Bei 4-poligen Tastern: zwei **diagonal gegenüberliegende** Beine verwenden.

---

## Zusammenfassung – Anzahl Drähte

- I2C-Bus: 4
- Stromversorgung (3V3/VIN): 7
- GND gemeinsam: 11
- Keypad ↔ Expander #1: 8
- Innentaster ↔ Expander #2: 1
- Buzzer: 3
- Sensoren (4× je 4 Drähte inkl. Spannungsteiler): 16
- Board-Link (D3/D4 ↔ GPIO13/14): 2
- Klingelknopf: 1

**Insgesamt ca. 53 Einzeldrähte.** Das lässt sich am schnellsten gruppenweise abarbeiten (erst Stromversorgung + GND, dann I2C, dann Sensoren, dann Rest).
