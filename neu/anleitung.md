# Alarmanlage – Verkabelung (Kurzfassung)

Zwei Boards:

- **Hauptknoten** – ESP8266 mit Sensoren, Tastenfeld, Buzzer, Innentaster.
  Hier liegt die komplette Alarmlogik.
  Sketch: `alarmanlage_hauptknoten/alarmanlage_hauptknoten.ino`
- **Kameraknoten** – ESP32-CAM mit Kamera, Klingelknopf, Webdashboard und
  Push-Meldungen. Reiner Komfort, die Anlage läuft auch ohne ihn weiter.
  Sketch: `kameraknoten/kameraknoten.ino` plus `stream.cpp` im selben Ordner
  (nicht das `CameraWebServer`-Beispiel – das spricht nicht mit dem
  Hauptknoten)

Stromversorgung beim Aufbau und Testen: **je ein USB-Kabel pro Board.**

---

## Was noch fehlt

| Teil | Anzahl | Wofür |
|---|---|---|
| Widerstand 1 kΩ | 4 | Spannungsteiler Echo |
| Widerstand 2 kΩ | 4 | Spannungsteiler Echo (2× 1 kΩ in Reihe geht auch) |

Die HC-SR04 geben auf dem Echo-Pin **5 V** aus. Der ESP8266 verträgt an den
GPIOs nur 3,3 V. Ohne Spannungsteiler stirbt der Chip früher oder später –
das ist kein optionaler Schritt.

---

## Stromversorgung

Jedes Board bekommt sein eigenes USB-Kabel. Vom NodeMCU aus versorgst du den
Rest des Hauptknotens:

| Abnehmer | Quelle am NodeMCU | Spannung |
|---|---|---|
| HC-SR04 (alle 4) | `VIN` | 5 V |
| PCF8574 (beide) | `3V3` | 3,3 V |
| Buzzer | `3V3`, Signal an `RX` | 3,3 V |

> **Die Expander müssen an 3,3 V, nicht an 5 V.** Auf den Modulen sitzen
> Pull-up-Widerstände an SDA und SCL, die auf VCC gehen. Bei 5 V lägen dann
> 5 V auf den I2C-Leitungen des ESP – das zerstört ihn.

`VIN` ist beim USB-Betrieb mit den 5 V der USB-Buchse verbunden. Falls dein
Board stattdessen einen Pin `VU` hat (LoLin/NodeMCU v3), nimm den.

**Alle GND miteinander verbinden** – auch die der beiden Boards
untereinander. Ohne gemeinsame Masse misst der HC-SR04 Unsinn und die
serielle Verbindung funktioniert nicht.

Das Elegoo-Netzteilmodul brauchst du in dieser Stufe nicht.

---

## Verbindung der beiden Boards

Drei Drähte, gekreuzt (TX geht auf RX):

| ESP8266 | Richtung | ESP32-CAM |
|---|---|---|
| D4 (GPIO2, TX) | → | GPIO13 (RX) |
| D3 (GPIO0, RX) | ← | GPIO14 (TX) |
| GND | — | GND (der neben 5V!) |

Beide arbeiten mit 3,3 V, ein Pegelwandler ist nicht nötig.

> **D3 ist am NodeMCU auch die FLASH-Taste (GPIO0).** Beim Programmieren
> kann die Verbindung stören – zieh den Draht von D3 ab, wenn ein Upload
> nicht anlaufen will. Außerdem müssen D3 und D4 (GPIO2) beim Start HIGH
> sein: Ist der ESP32-CAM stromlos, aber verbunden, kann er sie nach unten
> ziehen, und der Hauptknoten bleibt beim Start hängen. Am sichersten
> versorgst du beide Boards aus derselben Quelle.

---

## Adressen der Portexpander

Zwei der drei Expander werden benutzt. Die Adresse stellst du über die
Lötbrücken bzw. Jumper-Kappen an A0, A1, A2 ein:

| Expander | Adresse | A0 | A1 | A2 | Aufgabe |
|---|---|---|---|---|---|
| #1 | 0x20 | GND | GND | GND | Tastenfeld |
| #2 | 0x21 | **VCC** | GND | GND | Innentaster |

Bei Modulen mit nur zwei Stiftreihen gilt: Kappe drauf = HIGH, Kappe ab =
LOW. Dann ergibt sich ab Werk 0x27, und für #2 ziehst du die A0-Kappe ab
(0x26). Maßgeblich ist, was der Hauptknoten beim Start unter „Gefundene
I2C-Geräte“ ausgibt – diese Werte kommen in `ADR_KEYPAD` und `ADR_IO`.

---

## Verkabelung ESP8266 (Hauptknoten)

| Signal | NodeMCU | GPIO |
|---|---|---|
| SDA (beide Expander) | D1 | 5 |
| SCL (beide Expander) | D2 | 4 |
| TRIG (alle 4 Sensoren) | D8 | 15 |
| ECHO Sensor 1 (über Teiler) | D5 | 14 |
| ECHO Sensor 2 (über Teiler) | D6 | 12 |
| ECHO Sensor 3 (über Teiler) | D7 | 13 |
| ECHO Sensor 4 (über Teiler) | D0 | 16 |
| Link RX (vom ESP32-CAM) | D3 | 0 |
| Link TX (zum ESP32-CAM) | D4 | 2 |
| Buzzer `S` | RX | 3 |

Alle Pins sind jetzt belegt.

> **Vor jedem Upload auf den ESP8266 das Buzzer-Kabel von RX abziehen**, sonst
> bricht der Upload mit `Timed out waiting for packet header` ab. Danach
> wieder anstecken.

Die Echo-Leitungen müssen **direkt an den ESP**. Die Pulse sind 60 bis
1500 Mikrosekunden lang, ein I2C-Zugriff dauert schon über 100 µs – über den
Expander gemessen kommt nur Müll heraus.

## Verkabelung ESP32-CAM (Kameraknoten)

| Signal | ESP32-CAM |
|---|---|
| 5 V von der `5V`-Buchse des USB-Adapters | 5V |
| Masse (zur GND-Schiene) | GND **neben 5V** |
| Klingelknopf (gegen GND) | GPIO15 |
| Link TX (zum ESP8266) | GPIO14 |
| Link RX (vom ESP8266) | GPIO13 |

Mehr braucht der Kameraknoten nicht. Die Kamera selbst ist fest verdrahtet,
und GPIO4 ist die grelle Blitz-LED – die lässt du besser in Ruhe.

> **Nur den GND neben 5V benutzen.** Der mit GND beschriftete Pin zwischen
> IO0 und VCC ist bei manchen Boards kein Masse-Pin – steckt dort das
> GND-Kabel, startet die Kamera nicht. **IO12 frei lassen**: Er liegt direkt
> neben IO13, und liegt dort beim Start HIGH an, startet die Kamera ebenfalls
> nicht. Die Buchsen am USB-Adapter sind spiegelverkehrt zur beschrifteten
> Rückseite der Kamera – vor dem Verkabeln mit dem Multimeter die 5 V
> nachmessen.

## Verkabelung Expander #1 (0x20, Tastenfeld)

Das Tastenfeld hat 8 Pins. Mit den Beschriftungen nach oben, von links
gezählt: Pins 1–4 sind die **Zeilen**, Pins 5–8 die **Spalten**. Bei manchen
Pads ist es umgekehrt – dann im Sketch die beiden Vierergruppen
`zeilenPins` und `spaltenPins` tauschen.

| Keypad-Pin | Expander |
|---|---|
| 1 (Zeile 1) | P0 |
| 2 (Zeile 2) | P1 |
| 3 (Zeile 3) | P2 |
| 4 (Zeile 4) | P3 |
| 5 (Spalte 1) | P4 |
| 6 (Spalte 2) | P5 |
| 7 (Spalte 3) | P6 |
| 8 (Spalte 4) | P7 |

Dazu `VCC` an 3V3, `GND` an GND, `SDA` an D1, `SCL` an D2.

## Verkabelung Expander #2 (0x21, Innentaster)

| Anschluss | Expander |
|---|---|
| Innentaster | P1 |

Innentaster: ein Bein an P1, das andere an GND. Der 4-polige Taster hat
intern zwei fest verbundene Paare – nimm zwei **diagonal**
gegenüberliegende Beine, dann liegst du garantiert richtig.

P0 bleibt frei – der Sketch prüft daran, ob die Abfrage des Expanders
geklappt hat. Dort nichts anschließen. Dazu `VCC` an 3V3, `GND` an GND,
`SDA` an D1, `SCL` an D2.

## Buzzer (direkt am NodeMCU)

| Buzzer | NodeMCU |
|---|---|
| `+` (Mitte) | 3V3 |
| `−` | GND |
| `S` | RX (GPIO3) |

Der Sketch setzt einen **aktiven** Buzzer voraus (KY-012, piept von selbst).
`S` auf HIGH schaltet ihn ein.

## Spannungsteiler (4× identisch)

```
HC-SR04 ECHO ──[ 1 kΩ ]──┬── NodeMCU D5
                         │
                      [ 2 kΩ ]
                         │
                        GND
```

Am Abgriff liegen dann rund 3,3 V statt 5 V. Der Trigger braucht keinen
Teiler, der geht vom ESP zum Sensor.

---

## Sensoren montieren

Alle vier auf **eine** Seite des Türrahmens, waagerecht quer durch die
Öffnung zeigend, auf die gegenüberliegende Zarge:

| Sensor | Höhe |
|---|---|
| 1 | 30 cm |
| 2 | 70 cm |
| 3 | 110 cm |
| 4 | 150 cm |

Die Gegenseite sollte glatt sein, der Schall muss zurückkommen.

---

## Inbetriebnahme

1. Bibliotheken installieren: **Keypad** (Mark Stanley) und **Keypad_I2C**
   (Joe Young). Für den ESP32-CAM zusätzlich das Boardpaket „esp32".
2. Im Ordner `kameraknoten` in `zugangsdaten.h` `WLAN_SSID`,
   `WLAN_PASSWORT` und `DASHBOARD_PW` prüfen. Für Push-Meldungen aufs Handy
   zusätzlich `NTFY_THEMA` und in der App „ntfy“ dasselbe Thema abonnieren –
   Einrichtung in der Projektdokumentation, Abschnitt 7.
3. Beide Sketches flashen (beim Hauptknoten vorher Buzzer-Kabel von RX
   abziehen). Board für den Kameraknoten: **AI Thinker ESP32-CAM**,
   Partition Scheme **Huge APP (3MB No OTA/1MB SPIFFS)**.
4. Seriellen Monitor auf **115200 Baud**. Der Kameraknoten zeigt beim Start
   die IP-Adresse des Dashboards, alternativ geht `http://alarmanlage.local`.
5. Der Hauptknoten misst beim Start die Grundlinie – **Durchgang dabei frei
   halten**. Die vier Werte sollten grob der Rahmenbreite entsprechen.
6. Hand in den Durchgang → Alarm-Piepen
7. Während des Alarms `1234#` → Alarm aus, die Anlage bleibt aber scharf
8. Noch einmal `1234#` → Bestätigungston, Anlage geht auf FREI, leises Ticken
9. Durchlaufen → kein Alarm. FREI hält mindestens 5 s, danach schärft die
   Anlage, sobald der Durchgang 2 s frei ist (spätestens nach 20 s). Das
   Ticken läuft während der ganzen Freigabe
10. Dashboard im Browser öffnen: Live-Bild sichtbar, Zustand stimmt
11. Klingelknopf drücken → Ding-Dong am Buzzer, Meldung im Dashboard, Push
    aufs Handy (falls eingerichtet)
12. Im Dashboard Passwort eingeben und freischalten → Anlage geht auf FREI

Nach jeder Änderung an der Sensormontage neu starten, damit die Grundlinie
neu gemessen wird.

---

## Wenn etwas nicht geht

**Expander werden nicht gefunden:** SDA und SCL vertauscht, oder Adresse
falsch eingestellt. Der Hauptknoten zeigt beim Start, welche Adressen am Bus
hängen – dort müssen zwei verschiedene auftauchen. Diese Werte bei
`ADR_KEYPAD` und `ADR_IO` eintragen.

**Sensoren zeigen −1 oder Blödsinn:** GND nicht durchverbunden, oder der
Sensor bekommt nur 3,3 V statt 5 V.

**Ständiger Fehlalarm:** `SCHWELLE_CM` erhöhen (z. B. 25). Oder ein Sensor
zeigt auf etwas Bewegliches.

**Alarm löst gar nicht aus:** Grundlinie wurde gemessen, während etwas im
Weg stand. Durchgang frei räumen, Reset drücken.

**Beim Start `KEIN ECHO - wird NICHT ueberwacht`:** Dieser Sensor ist falsch
verkabelt oder bekommt keinen Schall zurück. Prüfen, dann Reset.

**Alarm mit `seit 3 s kein Echo` im Monitor:** Ein Sensor ist abgedeckt, ein
Kabel locker oder der Sensor verrutscht. Das ist Absicht – so fällt auf, wenn
jemand einen Sensor zuhält.

**Keypad reagiert falsch:** `zeilenPins` und `spaltenPins` im Sketch
tauschen.

**Buzzer bleibt stumm oder klickt nur:** Es ist ein passiver Buzzer. Im
Sketch `PASSIV_HZ` auf z. B. 2000 setzen.

**Ticken bei FREI zu laut:** `BUZZER_LEISE_PWM` oder `FREI_TICK_MS`
verkleinern; `FREI_TICK_MS = 0` schaltet es ganz ab.

**Anlage springt nach der Freigabe sofort wieder auf SCHARF:** Alter
Sketch-Stand. Den aktuellen `alarmanlage_hauptknoten.ino` flashen.

**Kamerabild bleibt schwarz, `Camera probe failed`:** Flachbandkabel sitzt
nicht richtig. Stecker vorsichtig öffnen, Kabel neu einschieben, schließen.

**`Brownout detector was triggered` bzw. `Neustart (Unterspannung)`:** Die
Spannung bricht ein. USB-Netzteil mit mindestens 1 A statt Laptop-Port,
kürzeres Kabel, kurze Drähte vom Adapter zum ESP32-CAM, ein Elko mit
470–1000 µF zwischen `5V` und `GND` direkt am Board, oder
`WLAN_SENDELEISTUNG` im Kameraknoten eine Stufe senken – Details in der
Projektdokumentation, Abschnitt 4.

**Dashboard zeigt „Keine Verbindung zur Anlage“ oder Freischalten wirkt
nicht:** Der Hauptknoten ist aus, die zwei Link-Drähte sind nicht
gekreuzt, die GND der Boards sind nicht verbunden, oder auf dem ESP32-CAM
läuft noch das `CameraWebServer`-Beispiel statt `kameraknoten.ino`.

**Upload am ESP8266 startet nicht:** Buzzer-Kabel von RX und Draht von D3
abziehen. D3 ist auch die FLASH-Taste.

**Hauptknoten startet nicht, solange die Kamera aus ist:** Der stromlose
ESP32-CAM zieht D3 oder D4 auf LOW. Beide Boards aus derselben Quelle
versorgen.
