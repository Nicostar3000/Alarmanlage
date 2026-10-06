# Alarmanlage – Projektdokumentation

Stand: 8. September 2026

---

## 1. Was gebaut wird

Eine Durchgangsüberwachung für einen Türrahmen mit Kamera, Klingel und
Webdashboard.

Vier Ultraschallsensoren messen quer durch die Öffnung. Steht jemand in der
Messlinie, ohne dass die Anlage vorher freigeschaltet wurde, gibt es Alarm.

Freigeschaltet wird auf drei Wegen:

- **von außen** über ein 4×4-Tastenfeld mit PIN
- **von innen** über einen Taster
- **aus der Ferne** über das Webdashboard, nachdem jemand geklingelt hat

### Ablauf

| Situation | Was passiert |
|---|---|
| Anlage scharf, jemand geht durch | Alarm-Piepen, 15 s lang |
| Richtige PIN eingegeben | Bestätigungston, Anlage geht auf FREI |
| Zustand FREI | langsames Piepen als Erinnerung |
| Durchgang benutzt, danach 2 s frei | Ton aus, Anlage schärft wieder |
| Freigabe 20 s ungenutzt | Anlage schärft von selbst wieder |
| Innentaster gedrückt | wie richtige PIN |
| 5× falsche PIN | Tastenfeld 60 s gesperrt |
| Klingelknopf gedrückt | drei Töne, Meldung im Dashboard |
| Im Dashboard freigeschaltet | wie richtige PIN |

### Aufbau: zwei Knoten mit klarer Rollenverteilung

**Hauptknoten (ESP8266).** Sensoren, Tastenfeld, Buzzer, Innentaster. Hier
liegt die komplette Alarmlogik.

**Kameraknoten (ESP32-CAM).** Kamera, Klingelknopf, Webdashboard.

Die Trennung ist Absicht: Fällt der Router aus, das Internet, das WLAN oder
der ESP32-CAM selbst, überwacht und alarmiert die Anlage unverändert weiter.
Nur Kamerabild und Fernfreigabe fehlen dann. Das Dashboard ist Komfort,
nicht Voraussetzung.

Die beiden reden über zwei Drähte seriell miteinander – kein Funk, kein
Broker, kein Raspberry Pi.

Warum überhaupt zwei Boards: Der ESP8266 kann keine Kamera, dafür fehlen ihm
RAM und Schnittstelle. Und das 4×4-Tastenfeld würde 8 GPIOs belegen – mit
den PCF8574-Portexpandern hängt es stattdessen am I2C-Bus und braucht nur
noch 2 Leitungen. Der zweite ESP8266 aus der ursprünglichen Planung bleibt
als Reserve liegen.

---

## 2. Teileliste

### Verbaut

| Teil | Anzahl | Zweck |
|---|---|---|
| ESP8266MOD (NodeMCU) | 1 | Hauptknoten (zweiter bleibt Reserve) |
| ESP32-CAM (AI-Thinker, mit Micro-USB) | 1 | Kameraknoten |
| PCF8574-Portexpander | 2 | Tastenfeld, Buzzer und Taster (dritter Reserve) |
| HC-SR04 Ultraschallsensor | 4 | Durchgangserkennung |
| 4×4-Matrix-Tastenfeld (8 Pins) | 1 | PIN-Eingabe |
| Buzzer 3-Pin (KY-012, aktiv) | 1 | Signal- und Alarmton |
| Taster 4-polig | 2 | Innentaster und Klingelknopf |
| Breadboard | 1–2 | Aufbau |
| Jumperkabel M-M und M-W | ~45 | Verkabelung |
| USB-Kabel (mit Datenleitungen) | 2 | Strom und Programmierung |

Beim zweiten Taster: falls du nur einen hast, tut fürs Erste jeder
Drahtkontakt gegen GND – auch zwei Jumperkabel, die du kurz zusammenhältst.

### Noch zu besorgen

| Teil | Anzahl | Wofür |
|---|---|---|
| Widerstand 1 kΩ | 4 | Spannungsteiler Echo |
| Widerstand 2 kΩ | 4 | Spannungsteiler Echo |

Statt 2 kΩ gehen auch zwei 1-kΩ-Widerstände in Reihe. Ein 1 kΩ / 2 kΩ-Teiler
macht aus 5 V rund 3,33 V.

### Vorhanden, aber hier nicht verbaut

| Modul | Was es macht | Möglicher Einsatz |
|---|---|---|
| ESP8266MOD (Nr. 2) | – | Reserve |
| PCF8574 (Nr. 3) | – | Reserve |
| Buzzer Nr. 2 | – | zweiter Signalgeber innen |
| Elegoo Breadboard-Netzteil | 5 V / 3,3 V aus 7–12 V | siehe Abschnitt 4 – für diesen Aufbau nicht nötig |
| KY-020 Neigungssensor | Kippschalter mit Feder | Sabotageschutz Außenkasten |
| GY-521 (MPU-6050) | Beschleunigung + Gyroskop | besserer Sabotageschutz per Interrupt |
| KY-038 Mikrofonmodul | Lautstärkeschwelle | nur als Log, für Alarm zu unzuverlässig |
| KY-008 Lasermodul | roter Laser 650 nm | echte Lichtschranke, braucht Empfänger und exakte Ausrichtung |
| IR-Reflexlichtschranke (TCRT5000) | Reflexion auf 1–25 mm | Türkontakt: offen oder zu |
| KY-022 IR-Empfänger | Fernbedienungssignale | Entsperren per Fernbedienung, sicherheitstechnisch schwach |
| DS1307 RTC | Echtzeituhr mit Batterie | Zeitstempel im Log ohne Internet |

---

## 3. Werkzeug

- Kleiner Kreuzschlitz-Schraubendreher
- Seitenschneider
- Multimeter (nicht zwingend, aber sehr hilfreich beim Fehlersuchen)
- Zum späteren Festeinbau: Lötkolben, Lötzinn, Schrumpfschlauch

---

## 4. Stromversorgung

### Beim Aufbau und Testen: USB

Jedes Board bekommt sein eigenes USB-Kabel. Der ESP32-CAM hat eine
Micro-USB-Buchse mit eigenem Seriell-Wandler – ein FTDI-Adapter ist nicht
nötig.

Vom NodeMCU aus versorgst du den Rest des Hauptknotens:

| Abnehmer | Quelle am NodeMCU | Spannung |
|---|---|---|
| HC-SR04 (alle 4) | `VIN` | 5 V |
| PCF8574 (beide) | `3V3` | 3,3 V |
| Buzzer | über Expander, `3V3` | 3,3 V |

> **Die Expander müssen an 3,3 V, nicht an 5 V.** Auf den Modulen sitzen
> Pull-up-Widerstände an SDA und SCL, die auf VCC gehen. Bei 5 V lägen dann
> 5 V auf den I2C-Leitungen des ESP – das zerstört ihn.

Ein USB-Port liefert 500 mA. Für den Hauptknoten reicht das: NodeMCU rund
70 mA, Sensoren zusammen 15 mA, Buzzer 30 mA.

`VIN` ist beim USB-Betrieb mit den 5 V der USB-Buchse verbunden. Falls dein
Board stattdessen einen Pin `VU` hat (LoLin/NodeMCU v3), nimm den.

**Alle GND miteinander verbinden** – auch die der beiden Boards
untereinander. Ohne gemeinsame Masse misst der HC-SR04 Unsinn und die
serielle Verbindung funktioniert nicht.

### Der ESP32-CAM ist zickig beim Strom

Beim Streamen zieht er kurzzeitig bis zu 500 mA. An einem schwachen
USB-Port oder mit einem dünnen Kabel bricht die Spannung ein, und im
Monitor steht `Brownout detector was triggered`.

Gegenmittel, in dieser Reihenfolge:

1. Anderes, kürzeres USB-Kabel
2. Port direkt am Rechner statt über einen Hub
3. Elko mit 470–1000 µF zwischen `5V` und `GND` direkt am Board

### Beim Festeinbau

Später, wenn die Anlage nicht mehr am Laptop hängt, brauchst du ein
**5-V-Schaltnetzteil mit mindestens 2 A**:

| Verbraucher | Normal | Spitze |
|---|---|---|
| ESP32-CAM (Streaming) | ~180 mA | bis 500 mA |
| ESP8266 NodeMCU | ~70 mA | ~350 mA |
| 4× HC-SR04 | ~15 mA | ~15 mA |
| Buzzer | ~30 mA | ~30 mA |

Sternförmig verkabeln – vom Netzteil zu jedem Board eine eigene Leitung,
nicht durchschleifen.

**Das Elegoo-Modul reicht dafür nicht.** Darauf sitzt ein
AMS1117-Linearregler, der die Differenz zwischen Ein- und Ausgangsspannung
als Wärme verbrennt. Bei 12 V rein und 500 mA raus sind das 3,5 Watt in
einem winzigen Gehäuse – das Ding geht in die thermische Abschaltung und
der ESP32-CAM startet ständig neu.

---

## 5. Software vorbereiten

Das muss **vor** dem ersten Verkabeln erledigt sein, sonst suchst du Fehler
an der falschen Stelle.

### 5.1 Boardpakete installieren

Die Arduino IDE kennt weder ESP8266 noch ESP32 ab Werk.

1. *Datei → Voreinstellungen*
2. Bei „Zusätzliche Boardverwalter-URLs" **beide** eintragen, durch Komma
   getrennt:
   ```
   http://arduino.esp8266.com/stable/package_esp8266com_index.json
   https://raw.githubusercontent.com/espressif/arduino-esp32/gh-pages/package_esp32_index.json
   ```
3. *Werkzeuge → Board → Boardverwalter*: „esp8266 by ESP8266 Community" und
   „esp32 by Espressif Systems" installieren. Dauert einige Minuten, die
   Pakete sind groß.

Boardauswahl:

| Knoten | Board | Besonderheit |
|---|---|---|
| Hauptknoten | NodeMCU 1.0 (ESP-12E Module) | – |
| Kameraknoten | AI Thinker ESP32-CAM | Partition Scheme: **Huge APP (3MB No OTA/1MB SPIFFS)** |

Ohne das richtige Partition Scheme passt der Kamera-Sketch nicht in den
Flash und der Upload bricht mit einer Größenmeldung ab.

### 5.2 Bibliotheken installieren

*Werkzeuge → Bibliotheken verwalten*:

- **Keypad** von Mark Stanley und Alexander Brevig
- **Keypad_I2C** von Joe Young

Alles Weitere (Wire, SoftwareSerial, esp_camera, WebServer) kommt mit den
Boardpaketen.

### 5.3 USB-Treiber

Auf beiden Boards sitzt ein USB-Seriell-Wandler, den das Betriebssystem
kennen muss. Schau nach, was auf dem kleinen Chip neben der Micro-USB-Buchse
steht:

- **CH340 / CH341** – Treiber von wch-ic.com (bei günstigen Boards üblich)
- **CP2102** – Treiber von Silicon Labs

**Windows:** Geräte-Manager (Win+X). Board ab- und wieder anstecken.
Erscheint ein Eintrag unter „Anschlüsse (COM & LPT)", passt alles – Port
nur noch in der IDE auswählen. Erscheint er unter „Andere Geräte" mit gelbem
Ausrufezeichen, fehlt der Treiber.

**Linux Mint:** Der CH340-Treiber ist im Kernel enthalten. Nach dem
Anstecken `dmesg | tail -20` im Terminal – dort sollte etwas wie
`ch341-uart converter now attached to ttyUSB0` stehen. Fehlt die
Berechtigung, hilft:
```
sudo usermod -aG dialout $USER
```
Danach einmal ab- und wieder anmelden.

### 5.4 Wenn ein Board nicht erkannt wird

Der Reihe nach:

1. **Anderes USB-Kabel.** Der häufigste Grund. Viele Ladekabel führen nur
   Strom und keine Daten. Dass die LED auf dem Board leuchtet, beweist nur,
   dass Spannung ankommt.
2. **Anderer USB-Port**, möglichst direkt am Rechner statt über einen Hub.
3. **Treiber** wie oben.
4. Beim Upload „Failed to connect": beim Verbindungsaufbau kurz die
   FLASH-Taste auf dem Board halten.
5. Buchstabensalat im Monitor: Baudrate auf **115200** stellen.

---

## 6. Aufbau Schritt für Schritt

> Grundregel: **vor jeder Änderung an der Verkabelung das USB-Kabel
> abziehen.** Nie umstecken, während ein Board läuft.

### Schritt 1 – ESP8266 aufs Breadboard

Der NodeMCU muss über der Mittelrille sitzen, linke Pinreihe auf der einen
Seite, rechte auf der anderen. Liegt er ganz auf einer Seite, sind
gegenüberliegende Pins kurzgeschlossen.

### Schritt 2 – Leerlauftest

Erst das Board allein testen, ohne jedes Bauteil. Blink-Beispiel flashen.
Klappt der Upload und blinkt die LED, ist die Grundlage in Ordnung.

Dasselbe für den ESP32-CAM: Board und Partition Scheme einstellen, das
Beispiel `CameraWebServer` flashen und schauen, ob ein Bild kommt. Wenn das
läuft, weißt du, dass Kamera und Toolchain funktionieren.

### Schritt 3 – Expander-Adressen einstellen

| Expander | Adresse | A0 | A1 | A2 | Aufgabe |
|---|---|---|---|---|---|
| #1 | 0x20 | GND | GND | GND | Tastenfeld |
| #2 | 0x21 | **VCC** | GND | GND | Buzzer, Innentaster |

Je nach Modul sind das Lötbrücken oder Pins. Ohne unterschiedliche Adressen
stören sie sich gegenseitig.

### Schritt 4 – I2C anschließen und prüfen

Beide Expander an:

| Expander | NodeMCU |
|---|---|
| VCC | 3V3 |
| GND | GND |
| SDA | D1 (GPIO5) |
| SCL | D2 (GPIO4) |

Dann einen I2C-Scanner-Sketch flashen (*Datei → Beispiele → Wire →
i2c_scanner*). Im Monitor müssen **0x20 und 0x21** auftauchen. Erst wenn das
steht, geht es weiter – alles Folgende hängt an diesem Bus.

### Schritt 5 – Tastenfeld an Expander #1

Das Tastenfeld hat 8 Pins. Mit den Beschriftungen nach oben, von links
gezählt: Pins 1–4 sind die **Zeilen**, Pins 5–8 die **Spalten**. Bei manchen
Pads ist es umgekehrt – dazu unten mehr.

| Keypad-Pin | Expander #1 |
|---|---|
| 1 (Zeile 1) | P0 |
| 2 (Zeile 2) | P1 |
| 3 (Zeile 3) | P2 |
| 4 (Zeile 4) | P3 |
| 5 (Spalte 1) | P4 |
| 6 (Spalte 2) | P5 |
| 7 (Spalte 3) | P6 |
| 8 (Spalte 4) | P7 |

### Schritt 6 – Buzzer und Innentaster an Expander #2

| Anschluss | Expander #2 |
|---|---|
| Buzzer `S` | P0 |
| Innentaster | P1 |

Buzzer: `+` (Mitte) an **3V3**, `−` an GND, `S` an P0. Der Sketch schaltet
P0 auf LOW, um den Buzzer einzuschalten.

Innentaster: ein Bein an P1, das andere an GND. Der 4-polige Taster hat
intern zwei fest verbundene Paare – nimm zwei **diagonal**
gegenüberliegende Beine, dann liegst du garantiert richtig.

Der Sketch setzt einen **aktiven** Buzzer voraus (KY-012, piept von selbst).
Ein passiver Buzzer lässt sich über I2C nicht ansteuern, weil dafür ein
PWM-Signal nötig wäre.

### Schritt 7 – Zwischentest Bedienung

`alarmanlage_hauptknoten.ino` flashen, Monitor auf 115200 Baud. Die Sensoren
fehlen noch, die Grundlinienmessung meldet deshalb Unsinn – egal.

Jede Taste einmal drücken: bei jedem Druck kommt ein kurzer Piep. Dann
`1234#` eingeben – es muss der dreistufige Bestätigungston kommen und im
Monitor `PIN richtig - Freigabe` stehen. Innentaster drücken: dasselbe.

Werden falsche Tasten erkannt, sind Zeilen und Spalten vertauscht. Im
Sketch die beiden Vierergruppen `zeilenPins` und `spaltenPins` tauschen und
neu flashen.

### Schritt 8 – Spannungsteiler bauen

Vier Stück, für jeden Sensor einen. Die HC-SR04 geben auf dem Echo-Pin
**5 V** aus, der ESP8266 verträgt an den GPIOs nur 3,3 V. Ohne Teiler
stirbt der Chip früher oder später – das ist kein optionaler Schritt.

```
HC-SR04 ECHO ──[ 1 kΩ ]──┬── NodeMCU D5
                         │
                      [ 2 kΩ ]
                         │
                        GND
```

Am Abgriff zwischen den beiden Widerständen liegen dann rund 3,3 V. Der
Trigger-Pin braucht keinen Teiler, der geht vom ESP zum Sensor.

### Schritt 9 – Sensoren anschließen

Alle vier teilen sich **einen** Trigger-Pin.

| Signal | NodeMCU | GPIO |
|---|---|---|
| TRIG (alle 4 Sensoren) | D8 | 15 |
| ECHO Sensor 1 (über Teiler) | D5 | 14 |
| ECHO Sensor 2 (über Teiler) | D6 | 12 |
| ECHO Sensor 3 (über Teiler) | D7 | 13 |
| ECHO Sensor 4 (über Teiler) | D0 | 16 |

VCC aller Sensoren an `VIN` (5 V), GND an GND.

Die Echo-Leitungen müssen **direkt an den ESP**. Die Pulse sind 60 bis
1500 Mikrosekunden lang, ein I2C-Zugriff dauert schon über 100 µs – über den
Expander gemessen kommt nur Müll heraus.

### Schritt 10 – Sensoren montieren

Alle vier auf **eine** Seite des Türrahmens, waagerecht quer durch die
Öffnung zeigend, auf die gegenüberliegende Zarge. Ungefähre Höhen:

| Sensor | Höhe |
|---|---|
| 1 | 30 cm |
| 2 | 70 cm |
| 3 | 110 cm |
| 4 | 150 cm |

So erwischst du Kinder, Erwachsene und jemanden, der sich duckt. Die
Gegenseite sollte glatt sein, der Schall muss zurückkommen. Türgriffe oder
Vorhänge in der Messlinie stören – Sensor dann versetzen.

### Schritt 11 – Test ohne Kamera

1. USB anstecken, Monitor auf 115200 Baud.
2. Beim Start misst der ESP die Grundlinie. **Durchgang dabei frei halten.**
   Die vier Werte sollten grob der Rahmenbreite entsprechen.
3. Hand in den Durchgang → Alarm-Piepen.
4. Am Keypad `1234#` → Bestätigungston, Anlage geht auf FREI.
5. Durchlaufen → nach 2 s Ruhe geht der Ton aus, Anlage ist wieder scharf.
6. Fünfmal eine falsche PIN → Tastenfeld ist 60 s gesperrt.

Ab hier funktioniert die Alarmanlage vollständig. Alles Weitere ist Zugabe.

### Schritt 12 – Kameraknoten anschließen

Klingelknopf an den ESP32-CAM:

| Signal | ESP32-CAM |
|---|---|
| Klingelknopf (gegen GND) | GPIO15 |

GPIO4 ist die grelle Blitz-LED – die lässt du besser unbelegt.

### Schritt 13 – Die beiden Boards verbinden

Drei Drähte, gekreuzt (TX geht auf RX):

| ESP8266 | Richtung | ESP32-CAM |
|---|---|---|
| D4 (GPIO2, TX) | → | GPIO13 (RX) |
| D3 (GPIO0, RX) | ← | GPIO14 (TX) |
| GND | — | GND |

Beide arbeiten mit 3,3 V, ein Pegelwandler ist nicht nötig.

> **D3 ist am NodeMCU auch die FLASH-Taste.** Beim Programmieren kann die
> Verbindung stören – zieh den Draht von D3 ab, wenn ein Upload nicht
> anlaufen will.

### Schritt 14 – Kameraknoten einrichten

Im Sketch `kameraknoten.ino` eintragen:

- `WLAN_SSID` und `WLAN_PASSWORT`
- `DASHBOARD_PW` – das Passwort fürs Freischalten aus der Ferne

Flashen, Monitor auf 115200 Baud. Beim Start zeigt er die IP-Adresse:

```
Dashboard erreichbar unter: http://192.168.x.x
```

Diese Adresse im Browser öffnen.

### Schritt 15 – Gesamttest

1. Dashboard zeigt das Kamerabild, aktualisiert sich etwa jede Sekunde.
2. Zustandsanzeige stimmt mit dem überein, was der Hauptknoten im Monitor
   meldet. Löst du am Türrahmen den Alarm aus, springt sie auf ALARM.
3. Klingelknopf drücken → drei Töne am Buzzer, Meldung im Dashboard.
4. Im Dashboard Passwort eingeben, freischalten → Anlage geht auf FREI,
   Bestätigungston.
5. USB-Kabel vom ESP32-CAM abziehen → die Alarmanlage muss unverändert
   weiterlaufen. Das ist der wichtigste Test des ganzen Aufbaus.

---

## 7. Wie das Dashboard funktioniert

Der ESP32-CAM stellt vier Adressen bereit:

| Adresse | Zweck |
|---|---|
| `/` | die Bedienseite |
| `/capture` | ein einzelnes JPEG |
| `/status` | Zustand und Klingel als JSON |
| `/freigeben?pw=…` | Freigabe auslösen |

Das Bild wird nicht als echter Videostream übertragen, sondern die Seite
holt sich alle 700 ms ein frisches Einzelbild. Das ist deutlich einfacher im
Code und blockiert die Verbindung nicht – ein MJPEG-Stream belegt sonst
dauerhaft einen Socket, und die Zustandsabfrage kommt nicht mehr durch. Für
eine Türklingel reicht das allemal.

Die Zustandsanzeige wird alle 1,5 s aktualisiert.

---

## 8. Was du im Code anpassen kannst

### Hauptknoten

| Einstellung | Bedeutung |
|---|---|
| `PIN_CODE` | deine PIN, Standard `1234` |
| `SCHWELLE_CM` | wie stark der Abstand fallen muss, Standard 15 |
| `FREIGABE_MS` | wie lange die Freigabe gilt, Standard 20 s |
| `DURCHGANG_ENDE_MS` | wie lange frei sein muss, bis der Durchgang als beendet gilt |
| `ALARM_MS` | wie lange der Alarm läuft, Standard 15 s |
| `MAX_FEHLVERSUCHE` | Fehlversuche bis zur Sperre, Standard 5 |
| `SPERRE_MS` | Sperrdauer, Standard 60 s |
| `ADR_KEYPAD` / `ADR_IO` | I2C-Adressen der Expander |

### Kameraknoten

| Einstellung | Bedeutung |
|---|---|
| `WLAN_SSID` / `WLAN_PASSWORT` | Zugangsdaten |
| `DASHBOARD_PW` | Passwort fürs Freischalten |
| `KLINGEL_ANZEIGE_MS` | wie lange das Klingeln im Dashboard steht |
| `FRAMESIZE_VGA` | Bildgröße, kleiner = flüssiger |

---

## 9. Fehlersuche

| Symptom | Ursache |
|---|---|
| Expander nicht gefunden | SDA/SCL vertauscht oder Adresse falsch – mit I2C-Scanner prüfen |
| ESP stirbt oder verhält sich wirr | Expander an 5 V statt 3,3 V – dann liegen 5 V auf dem I2C-Bus |
| Sensoren zeigen −1 oder Unsinn | GND nicht durchverbunden, oder Sensor bekommt nur 3,3 V statt 5 V |
| Ständiger Fehlalarm | `SCHWELLE_CM` erhöhen (z. B. 25), oder ein Sensor zeigt auf etwas Bewegliches |
| Alarm löst nie aus | Grundlinie wurde gemessen, während etwas im Weg stand – frei räumen, Reset |
| Keypad meldet falsche Tasten | `zeilenPins` und `spaltenPins` im Sketch tauschen |
| Buzzer stumm oder klickt nur | Passiver Buzzer – direkt an einen freien Pin und auf `tone()` umbauen |
| Kamerabild schwarz, `Camera probe failed` | Flachbandkabel sitzt nicht richtig – Stecker öffnen, neu einschieben |
| `Brownout detector was triggered` | Spannung bricht ein – anderes Kabel, anderer Port, Elko am Board |
| Upload zu groß beim ESP32-CAM | falsches Partition Scheme, siehe 5.1 |
| Dashboard zeigt Zustand nicht | Link-Drähte nicht gekreuzt, oder GND der Boards nicht verbunden |
| Upload am ESP8266 startet nicht | Draht von D3 abziehen, D3 ist auch die FLASH-Taste |
| Board nicht erkannt | siehe 5.4 |

---

## 10. Grenzen dieses Aufbaus

Das ist ein Funktionsmuster, keine zertifizierte Sicherheitsanlage. Ehrlich
benannt:

- **Das Dashboard läuft über HTTP, nicht HTTPS.** Passwort und Kamerabild
  gehen unverschlüsselt durchs Netz. Im eigenen WLAN ist das vertretbar,
  aber gib das Dashboard **nicht per Portweiterleitung ins Internet frei**.
  Wenn du von unterwegs drauf willst, richte WireGuard oder Tailscale auf
  einem Gerät zuhause ein und geh über den Tunnel.
- Die PIN steht im Klartext im Flash. Wer den ESP in die Hand bekommt und
  auslesen kann, hat sie. Ein Hash wäre besser.
- Das Dashboard-Passwort steht ebenfalls im Klartext im Code.
- Der Buzzer ist ein Signalgeber, keine Sirene. Zur Abschreckung braucht es
  100 dB+ über Relais oder MOSFET.
- Bei Stromausfall ist die Anlage aus.
- Ultraschall reagiert auf Temperatur. Bei starken Schwankungen im
  Außenbereich driftet die Grundlinie.
- Der Außenkasten ist nicht gegen Abreißen gesichert.
- Es wird nichts aufgezeichnet. Wer klingelt, während niemand ins Dashboard
  schaut, hinterlässt keine Spur.

---

## 11. Ausbaustufen

1. **Zugriff von unterwegs** über WireGuard oder Tailscale statt
   Portweiterleitung.
2. **PIN als Hash speichern** statt im Klartext.
3. **Sabotageschutz** – GY-521 in den Außenkasten. Am Hauptknoten sind alle
   Pins belegt, aber am I2C-Bus ist Platz: der MPU-6050 hängt sich einfach
   mit dazu (Adresse 0x68).
4. **Richtige Sirene** über ein Relaismodul.
5. **Bilder speichern** bei Klingeln oder Alarm – der ESP32-CAM hat einen
   SD-Slot. Achtung: dann sind GPIO13, 14 und 15 belegt, die Link-Leitungen
   müssten umziehen.
6. **Türkontakt** mit der IR-Reflexlichtschranke, damit die Anlage weiß, ob
   die Tür überhaupt zu ist.
7. **Ereignis-Log** mit Zeitstempeln. Der ESP32-CAM holt sich die Zeit per
   NTP, für den Betrieb ohne Internet käme die DS1307 zum Einsatz.

---

## 12. Dateien

| Datei | Inhalt |
|---|---|
| `alarmanlage_hauptknoten.ino` | Sketch für den ESP8266 – Sensoren, Keypad, Alarmlogik |
| `kameraknoten.ino` | Sketch für den ESP32-CAM – Kamera, Klingel, Dashboard |
| `anleitung.md` | Kurzfassung der Verkabelung |
| `projektdokumentation.md` | dieses Dokument |
| `keypadknoten.ino` | alte Variante mit zwei ESP8266 und ESP-NOW |
| `sensorknoten.ino` | alte Variante mit zwei ESP8266 und ESP-NOW |

Die beiden alten Sketches brauchst du nur, falls Außenkasten und Türrahmen
doch weiter auseinanderliegen als etwa ein Meter – dann wird I2C unzuverlässig
und eine Zwei-Board-Lösung mit Funk ist der bessere Weg.
