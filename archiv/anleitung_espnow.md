# Alarmanlage – Aufbau ohne Kamera

Zwei ESP8266, die per ESP-NOW direkt miteinander funken. Kein WLAN-Router,
kein Raspberry Pi nötig.

- **Knoten A – Keypad:** 4×4-Tastenfeld + Buzzer, sitzt im Außenkasten
- **Knoten B – Sensoren:** 4× HC-SR04 + Buzzer + Innentaster, sitzt am Türrahmen

## Was noch fehlt

| Teil                     | Anzahl | Wofür                                             |
|--------------------------|--------|---------------------------------------------------|
| Widerstand 1 kΩ          | 4      | Spannungsteiler Echo                              |
| Widerstand 2 kΩ          | 4      | Spannungsteiler Echo (2× 1 kΩ in Reihe geht auch) |
| Steckbrett + Jumperkabel | –      | Aufbau                                            |

Die HC-SR04 geben auf dem Echo-Pin **5 V** aus. Der ESP8266 verträgt an den
GPIOs nur 3,3 V. Ohne Spannungsteiler stirbt der Chip früher oder später –
das ist kein optionaler Schritt.

---

## Verkabelung Knoten A (Keypad)

Das Tastenfeld hat 8 Pins. Von links gezählt (mit den Beschriftungen nach
oben): Pins 1–4 sind die **Zeilen**, Pins 5–8 die **Spalten**. Bei manchen
Pads ist es umgekehrt – falls Tasten falsch erkannt werden, die beiden
Vierergruppen im Sketch tauschen.

| Keypad-Pin   | NodeMCU | GPIO |
|--------------|---------|------|
| 1 (Zeile 1)  | D0      | 16   |
| 2 (Zeile 2)  | D1      | 5    |
| 3 (Zeile 3)  | D2      | 4    |
| 4 (Zeile 4)  | D5      | 14   |
| 5 (Spalte 1) | D6      | 12   |
| 6 (Spalte 2) | D7      | 13   |
| 7 (Spalte 3) | D3      | 0    |
| 8 (Spalte 4) | D4      | 2    |

Buzzer:

| Buzzer     | NodeMCU     |
|------------|-------------|
| S          | D8 (GPIO15) |
| \+ (Mitte) | 3V3         |
| −          | GND         |

> **Wichtig:** D3, D4 und D8 sind Boot-Pins. Beim Einschalten darf keine
> Taste gedrückt sein, sonst startet das Board nicht. Wenn der ESP nach dem
> Flashen nicht bootet: Finger vom Keypad und Reset drücken.

## Verkabelung Knoten B (Sensoren)

Alle vier HC-SR04 teilen sich **einen** Trigger-Pin. Die Echo-Leitungen gehen
je über einen Spannungsteiler.

| Signal                 | NodeMCU | GPIO |
|------------------------|---------|------|
| TRIG (alle 4 Sensoren) | D5      | 14   |
| ECHO Sensor 1          | D1      | 5    |
| ECHO Sensor 2          | D2      | 4    |
| ECHO Sensor 3          | D6      | 12   |
| ECHO Sensor 4          | D7      | 13   |
| Buzzer S               | D8      | 15   |
| Innentaster            | D3      | 0    |

Innentaster: ein Bein an D3, das andere an GND. Der 4-polige Taster hat
intern zwei verbundene Paare – nimm zwei Beine, die **diagonal**
gegenüberliegen, dann liegst du garantiert richtig.

### Spannungsteiler (4× identisch aufbauen)

```
HC-SR04 ECHO ──[ 1 kΩ ]──┬── NodeMCU D1
                         │
                      [ 2 kΩ ]
                         │
                        GND
```

Am Abgriff liegen dann rund 3,3 V statt 5 V.

### Stromversorgung

Das Elegoo-Modul aufs Steckbrett stecken und mit dem Steckernetzteil
(7–12 V) versorgen. Jumper so setzen:

- eine Schiene auf **5 V** → VCC aller HC-SR04, und über `VIN` der NodeMCU
- die andere Schiene auf **3,3 V** → Buzzer

**Alle GND miteinander verbinden** – Netzteilmodul, beide NodeMCU, alle
Sensoren. Ohne gemeinsame Masse misst der HC-SR04 Unsinn.

Fürs Testen kannst du die NodeMCU auch einfach per USB am Laptop lassen,
dann brauchst du VIN nicht.

---

## Sensoren montieren

Alle vier Sensoren auf **eine** Seite des Türrahmens, waagerecht quer durch
die Öffnung zeigend, auf die gegenüberliegende Zarge. Höhen ungefähr:

- Sensor 1: 30 cm
- Sensor 2: 70 cm
- Sensor 3: 110 cm
- Sensor 4: 150 cm

So erwischst du Kinder, Erwachsene und jemanden, der sich duckt. Die
Gegenseite sollte glatt sein – der Schall muss zurückkommen. Bei Türgriffen
oder Vorhängen in der Messlinie den Sensor ein Stück versetzen.

---

## Software aufspielen

1. Arduino IDE öffnen, unter *Datei → Voreinstellungen* diese Boardverwalter-URL eintragen: `http://arduino.esp8266.com/stable/package_esp8266com_index.json`
2. *Werkzeuge → Board → Boardverwalter* → „esp8266" installieren
3. *Werkzeuge → Bibliotheken verwalten* → **Keypad** von Mark Stanley installieren
4. Board auswählen: „NodeMCU 1.0 (ESP-12E Module)"
5. `keypadknoten.ino` auf den ersten ESP flashen, `sensorknoten.ino` auf den zweiten

Im Sketch anpassen:

- `PIN_CODE` – deine Wunsch-PIN (Standard `1234`)
- `AKTIVER_BUZZER` – auf `false`, falls deine Buzzer nicht von selbst piepen,  
  sondern nur klicken
- `SCHWELLE_CM` – wie stark sich der Abstand ändern muss

---

## Inbetriebnahme

1. Beide Boards mit Strom versorgen, seriellen Monitor auf **115200 Baud**
2. Der Sensorknoten misst beim Start die Grundlinie – **Durchgang dabei frei halten**. Die vier Werte erscheinen im Monitor und sollten grob der Rahmenbreite entsprechen.
3. Hand in den Durchgang halten → Alarm-Piepen
4. Auf dem Keypad `1234#` eingeben → Bestätigungston, Anlage geht auf FREI (langsames Piepen)
5. Durchlaufen → nach 2 s Ruhe geht der Ton aus, Anlage ist wieder scharf
6. Innentaster drücken → dasselbe wie richtige PIN

Nach jeder Änderung an der Sensormontage einmal neu starten, damit die
Grundlinie neu gemessen wird.

---

## Wenn etwas nicht geht

**Sensoren zeigen −1 oder Blödsinn:** GND nicht verbunden, oder der Sensor
bekommt nur 3,3 V statt 5 V.

**Ständiger Fehlalarm:** `SCHWELLE_CM` erhöhen (z. B. 25). Oder ein Sensor
zeigt auf etwas Bewegliches.

**Alarm löst gar nicht aus:** Grundlinie wurde gemessen, während etwas im
Weg stand. Durchgang frei räumen, Reset drücken.

**Keypad reagiert falsch:** Die zwei Vierergruppen `zeilenPins` und
`spaltenPins` im Sketch tauschen.

**Keypad-Knoten bootet nicht:** Taste beim Einschalten gedrückt. Loslassen,
Reset.

**Freigabe kommt nicht an:** Beide Boards müssen auf `WIFI_KANAL 1` stehen.
Reichweite testweise auf einen Meter verkürzen.

---

## Was hier noch fehlt (bewusst)

Das ist ein Funktionsmuster, keine Sicherheitsanlage:

- Die PIN steht im Klartext im Flash und wird per ESP-NOW unverschlüsselt  
  als Broadcast gesendet. Jeder mit einem ESP8266 in Reichweite kann die  
  Freigabe mitlesen oder selbst senden. Für den echten Einsatz gehört dort  
  ESP-NOW-Verschlüsselung mit einem PMK/LMK hin.
- Kein Schutz gegen Ausprobieren der PIN – eine Sperre nach 5 Fehlversuchen  
  wäre der nächste Schritt.
- Der Buzzer ist ein Signalgeber, keine Sirene. Für Abschreckung brauchst du  
  etwas mit 100 dB+ über ein Relais oder einen MOSFET.
- Bei Stromausfall ist die Anlage aus.

Kamera, Klingel und Webdashboard kommen später obendrauf – dann kommt ein
ESP32-CAM als dritter Knoten dazu und der Sensorknoten meldet seinen Zustand
zusätzlich per MQTT.

<https://www.amazon.de/gp/product/B0H334FXFD/ref=ox_sc_act_title_1?smid=A2OYQMAUQB5NOO>