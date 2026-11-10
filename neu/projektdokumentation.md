# Alarmanlage – Projektdokumentation

Stand: 6. Oktober 2026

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
| Zustand FREI | leises Ticken, einmal pro Sekunde |
| Die ersten 5 s nach der Freigabe | kein Alarm, egal was die Sensoren sehen |
| Nach 5 s | Anlage schärft, sobald der Durchgang 2 s am Stück frei ist |
| Nach 20 s | Anlage schärft auf jeden Fall, auch wenn noch jemand drinsteht |
| Erneute Freigabe während FREI | die Zeit beginnt von vorn |
| Innentaster gedrückt | wie richtige PIN |
| 5× falsche PIN | Tastenfeld 60 s gesperrt |
| Ein Sensor liefert 3 s lang kein Echo (abgedeckt, abgesteckt) | Alarm, einmal pro Störung |
| Ein Sensor hat schon beim Start kein Echo | wird nicht überwacht, Meldung im Monitor |
| Freigabe während ALARM (PIN, Taster oder Dashboard) | nur Alarm aus, Anlage bleibt scharf – erst die nächste Freigabe gibt frei |
| Klingelknopf gedrückt | Ding-Dong, Meldung im Dashboard, Push mit Foto aufs Handy |
| Alarm | zusätzlich Push mit Foto aufs Handy |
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
| ESP32-CAM (AI-Thinker) mit USB-Adapter (ESP32-CAM-MB) | 1 | Kameraknoten |
| PCF8574-Portexpander | 2 | Tastenfeld und Innentaster (dritter Reserve) |
| HC-SR04 Ultraschallsensor | 4 | Durchgangserkennung |
| 4×4-Matrix-Tastenfeld (8 Pins) | 1 | PIN-Eingabe |
| Buzzer 3-Pin (KY-012, aktiv) | 1 | Signal- und Alarmton |
| Taster 4-polig | 2 | Innentaster und Klingelknopf |
| Breadboard | 1–2 | Aufbau |
| Jumperkabel M-M und M-W | 53 | Verkabelung (Aufstellung in `steckanleitung.md`) |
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

Jedes Board bekommt sein eigenes USB-Kabel. Der ESP32-CAM selbst hat keine
USB-Buchse: Zum Programmieren steckt er auf seinem USB-Adapter (ESP32-CAM-MB)
mit eigenem Seriell-Wandler – ein FTDI-Adapter ist nicht nötig. Im Betrieb
ist er einzeln verkabelt und kann nicht auf dem Adapter sitzen. Den Strom
liefert der Adapter trotzdem, über zwei Kabel – siehe Schritt 12.

Vom NodeMCU aus versorgst du den Rest des Hauptknotens:

| Abnehmer | Quelle am NodeMCU | Spannung |
|---|---|---|
| HC-SR04 (alle 4) | `VIN` | 5 V |
| PCF8574 (beide) | `3V3` | 3,3 V |
| Buzzer | `3V3`, Signal an `RX` | 3,3 V |

> **Die Expander müssen an 3,3 V, nicht an 5 V.** Auf den Modulen sitzen
> Pull-up-Widerstände an SDA und SCL, die auf VCC gehen. Bei 5 V lägen dann
> 5 V auf den I2C-Leitungen des ESP – das zerstört ihn.

Ein USB-Port liefert 500 mA. Für den Hauptknoten reicht das: NodeMCU rund
70 mA, Sensoren zusammen 15 mA, Buzzer 30 mA.

`VIN` ist beim USB-Betrieb mit den 5 V der USB-Buchse verbunden. Falls dein
Board stattdessen einen Pin `VU` hat (LoLin/NodeMCU v3), nimm den.

Den ESP32-CAM an die 5-V-Schiene zu hängen (sein Pin `5V`) hat **im Test
nicht funktioniert**: Die Kamera kam zwar ins WLAN, das Dashboard lief aber
nicht – über den Adapter sofort. Die Schiene hängt am `VIN` des NodeMCU,
hinter einer Diode, und alles teilt sich einen USB-Port mit höchstens 500 mA.
Fürs Verbinden mit dem WLAN reicht das gerade; sobald Bilder gesendet werden,
zieht der ESP32-CAM kurz bis 500 mA allein, die Spannung bricht ein, und er
startet neu. Im Router steht er dabei weiter als verbunden, weil er sich nach
jedem Neustart sofort wieder anmeldet. Deshalb bekommt er seinen Strom über
den Adapter. Nie beide Wege gleichzeitig – ein Board, eine 5-V-Quelle.

Weil die beiden Boards dann getrennt versorgt werden: Die Kamera muss Strom
haben, bevor der Hauptknoten startet, oder gleichzeitig (siehe Schritt 13).
Am einfachsten beide USB-Kabel an dasselbe Mehrfach-Netzteil.

**Alle GND miteinander verbinden** – auch die der beiden Boards
untereinander. Ohne gemeinsame Masse misst der HC-SR04 Unsinn und die
serielle Verbindung funktioniert nicht.

### Der ESP32-CAM ist zickig beim Strom

Beim Streamen zieht er kurzzeitig bis zu 500 mA. An einem schwachen
USB-Port oder mit einem dünnen Kabel bricht die Spannung ein, im Monitor
steht `Brownout detector was triggered` und im Dashboard unter „Ereignisse“
`Neustart (Unterspannung), Kamera auf Standard`.

Gegenmittel, in dieser Reihenfolge:

1. USB-Netzteil mit mindestens 1 A (besser 2 A) statt Laptop-Port, Hub oder
   Powerbank
2. Kurzes, dickes USB-Kabel – dünne Billigkabel verlieren viel Spannung
3. Die beiden Drähte vom Adapter zum ESP32-CAM (`5V`, `GND`) so kurz wie
   möglich, direkt von Pin zu Pin statt über Breadboard-Schienen, am besten
   je zwei Drähte nebeneinander. Steckbrücken und Breadboard-Kontakte kosten
   bei 500 mA schnell 0,3–0,4 V.
4. Elko mit 470–1000 µF (mindestens 10 V) zwischen `5V` und `GND` direkt am
   Board – Minus-Streifen an GND
5. WLAN-Sendeleistung senken: `WLAN_SENDELEISTUNG` in `kameraknoten.ino`.
   Sie steht auf `WIFI_POWER_19_5dBm`, der vollen Leistung ab Werk – das
   Livebild braucht sie (siehe Abschnitt 7 „Flüssiges Bild“). Erst wenn
   die Punkte 1–4 nicht reichen, stufenweise senken: `WIFI_POWER_17dBm`,
   `_15dBm`, `_13dBm`. Das kostet Reichweite und Bildrate.

Zum Prüfen mit dem Multimeter zwischen `5V` und `GND` am ESP32-CAM messen,
während das Live-Bild läuft: ab 4,75 V passt es, unter 4,5 V reicht die
Versorgung nicht.

Den Brownout-Schutz im Code abzuschalten, wie es oft im Internet steht, ist
keine Lösung: Dann läuft der ESP mit zu wenig Spannung weiter und hängt sich
auf oder rechnet falsch, statt sauber neu zu starten.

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

Alles Weitere (Wire, SoftwareSerial, esp_camera, WebServer, ESPmDNS) kommt
mit den Boardpaketen.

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

Das Beispiel ist **nur dieser Test**. Es spricht nicht mit dem Hauptknoten –
für die Anlage kommt später `kameraknoten.ino` drauf (Schritt 14).

### Schritt 3 – Expander-Adressen einstellen

Beide Expander hängen am selben Bus und brauchen deshalb **unterschiedliche**
Adressen. Eingestellt wird über A0, A1, A2 – je nach Modul Lötbrücken oder
gelbe Jumper-Kappen.

| Expander | Adresse | A0 | A1 | A2 | Aufgabe |
|---|---|---|---|---|---|
| #1 | 0x20 | GND | GND | GND | Tastenfeld |
| #2 | 0x21 | **VCC** | GND | GND | Innentaster |

Die Module gibt es in zwei Bauformen:

- **Drei Stifte pro Adresszeile:** Die Kappe sitzt entweder auf der
  „+“-Seite (VCC) oder auf der „−“-Seite (GND). Einstellung wie in der Tabelle.
- **Nur zwei Stiftreihen:** Kappe drauf heißt HIGH, Kappe ab heißt LOW. Ab
  Werk sind alle drei gesteckt (0x27); für #2 die A0-Kappe abziehen (0x26).
  Dann diese beiden Werte im Sketch eintragen.

Egal welche Bauform: Maßgeblich ist, was der Hauptknoten beim Start unter
„Gefundene I2C-Geräte“ ausgibt. Stehen dort andere Adressen, trägst du sie
oben im Sketch bei `ADR_KEYPAD` und `ADR_IO` ein.

### Schritt 4 – I2C anschließen und prüfen

Beide Expander an:

| Expander | NodeMCU |
|---|---|
| VCC | 3V3 |
| GND | GND |
| SDA | D1 (GPIO5) |
| SCL | D2 (GPIO4) |

Dann schon jetzt `alarmanlage_hauptknoten.ino` flashen (Bibliotheken aus
5.2 müssen installiert sein), Monitor auf 115200 Baud. Der Sketch durchsucht
beim Start den Bus; unter „Gefundene I2C-Geräte“ müssen **zwei verschiedene
Adressen** auftauchen, normalerweise 0x20 und 0x21. Dass die Sensoren noch
`KEIN ECHO` melden, ist egal. Erst wenn die Adressen stehen, geht es weiter –
alles Folgende hängt an diesem Bus.

Einen fertigen I2C-Scanner-Sketch besser nicht nehmen: Der benutzt die
Standard-Pins des ESP8266, SDA an D2 und SCL an D1 – genau umgekehrt wie
hier verkabelt – und findet deshalb nichts. Der Hauptknoten-Sketch kennt die
richtigen Pins und erkennt sogar vertauscht gesteckte Leitungen.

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

### Schritt 6 – Buzzer und Innentaster

Der Buzzer hängt **direkt am NodeMCU**, nicht am Expander:

| Buzzer | NodeMCU |
|---|---|
| `+` (Mitte) | 3V3 |
| `−` | GND |
| `S` | RX (GPIO3) |

Der Innentaster hängt an Expander #2:

| Anschluss | Expander #2 |
|---|---|
| Innentaster | P1 |

Innentaster: ein Bein an P1, das andere an GND. Der 4-polige Taster hat
intern zwei fest verbundene Paare – nimm zwei **diagonal**
gegenüberliegende Beine, dann liegst du garantiert richtig.

P0 bleibt frei. Der Sketch prüft daran, ob die Abfrage des Expanders
geklappt hat – ein gestörter Lesewert soll die Anlage nicht freigeben.

Der Sketch setzt einen **aktiven** Buzzer voraus (KY-012, piept von selbst).
`S` auf HIGH schaltet ihn ein. Bei einem **passiven** Buzzer (piept nicht von
selbst, klickt nur) im Sketch `PASSIV_HZ` auf z. B. 2000 setzen. Reagiert dein
Modul andersherum, also bei LOW, in `buzzer()` und `setup()` HIGH und LOW
tauschen.

Die Klingel spielt ein Ding-Dong mit zwei Tonhöhen. Auf einem aktiven Buzzer
klingt das etwas rau, weil er eigentlich nur einen Ton kann; auf einem
passiven klingt es sauber. Ist es zu schräg, `KLINGEL_DING_HZ` und
`KLINGEL_DONG_HZ` auf 0 setzen – dann bleibt der Rhythmus „kurz – lang“.

Beim KY-012 ist der mittlere Pin meist gar nicht angeschlossen – der Buzzer
hängt dann direkt zwischen `S` und `−` und zieht seine 20–30 mA aus dem
RX-Pin. Ein ESP8266-Pin ist für etwa 12 mA ausgelegt. Für den Testaufbau
geht das in der Regel; beim Festeinbau den Buzzer besser über einen
Transistor schalten (z. B. BC547 mit 1 kΩ an der Basis) – darüber lässt sich
später auch eine Sirene ansteuern.

> **Vor jedem Upload auf den ESP8266 das `S`-Kabel von RX abziehen.** Über
> RX schickt der Rechner den Sketch aufs Board – mit dem Buzzer dran bricht
> der Upload mit `Timed out waiting for packet header` ab. Nach dem Upload
> wieder anstecken.

### Schritt 7 – Zwischentest Bedienung

`alarmanlage_hauptknoten.ino` flashen (Buzzer-Kabel dabei ab, danach wieder
dran), Monitor auf 115200 Baud. Die Sensoren fehlen noch, die
Grundlinienmessung meldet deshalb für alle vier `KEIN ECHO` – egal.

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

Weil der Trigger gemeinsam ist, senden bei jeder Messung alle vier Sensoren.
Der Sketch misst deshalb auch alle vier Echos gleichzeitig aus, alle 60 ms.
Alarm gibt es erst, wenn ein Sensor zweimal hintereinander einen kürzeren
Abstand misst (`TREFFER_NOETIG`) – einzelne Ausreißer lösen nichts aus. Wer
durchgeht, muss dafür nur gut 0,1 s in der Messlinie sein; das reicht auch
bei zügigem Gehen.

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
4. Noch während des Alarms `1234#` → ein langer Piep, der Alarm ist aus,
   die Anlage bleibt aber scharf (Monitor: `Alarm ausgeschaltet`).
5. Noch einmal `1234#` → Bestätigungston, Anlage geht auf FREI, leises
   Ticken.
6. Durchlaufen → kein Alarm. Die Anlage bleibt mindestens 5 s auf FREI und
   schärft danach, sobald der Durchgang 2 s frei ist, spätestens nach 20 s
   (Monitor: `Freigabe abgelaufen`, `>> SCHARF`). Das Ticken hört dann auf.
7. Fünfmal eine falsche PIN → Tastenfeld ist 60 s gesperrt.
8. Einen Sensor mit einem Tuch abdecken → nach etwa 3 s Alarm, im Monitor
   `Sensor x: seit 3 s kein Echo`. Tuch weg → `Echo wieder da`.

Ab hier funktioniert die Alarmanlage vollständig. Alles Weitere ist Zugabe.

### Schritt 12 – Kameraknoten anschließen

Zum Programmieren sitzt die Kamera auf ihrem USB-Adapter. Für den Betrieb
nimmst du sie ab und verkabelst die Pins einzeln. Die Beschriftung steht auf
der Rückseite der Kamera; eine Reihe beginnt mit `5V`, die andere mit `3V3`:

```
Reihe mit 5V                         Reihe mit 3V3
────────────────────────────────     ────────────────────────────────
5V    ← 5V-Buchse des Adapters       3V3   frei  (nie 5 V hier!)
GND   → blaue GND-Schiene            IO16  frei  (intern belegt)
IO12  FREI LASSEN!                   IO0   frei
IO13  ← NodeMCU D4                   GND   NICHT benutzen, siehe unten
IO15  ← Klingeltaster                VCC   frei  (ist ein Ausgang)
IO14  → NodeMCU D3                   U0R   nur für Monitor: Adapter U0R
IO2   frei                           U0T   nur für Monitor: Adapter U0T
IO4   frei  (Blitz-LED)              GND   frei
```

> **Nur den GND neben 5V benutzen.** Der mit GND beschriftete Pin zwischen
> IO0 und VCC ist bei manchen Boards kein Masse-Pin. Liegt dort euer
> GND-Kabel, startet die Kamera nicht – auf dem Adapter fällt das nicht auf,
> mit einzelnen Kabeln schon. Gegenprobe mit dem Multimeter, Kamera
> stromlos: Zwischen den beiden GND-Pins muss Durchgang sein.
>
> **IO12 frei lassen.** Er liegt direkt neben IO13. Liegt dort beim Start
> HIGH an, etwa weil das Kabel von D4 einen Pin verrutscht ist, startet die
> Kamera nicht; im Monitor steht `flash read err, 1000`.

**Strom über den Adapter:** Adapter-Buchse `5V` an den Pin `5V` der Kamera,
Adapter-Buchse `GND` an die blaue Schiene, Adapter per USB an ein Netzteil
(≥ 1 A) oder den Rechner. Die Buchsen am Adapter sind gegenüber der
beschrifteten Rückseite **spiegelverkehrt**. Deshalb: Kamera aufstecken, auf
dem Adapter die Ecke mit dem 5V-Pin markieren, Kamera abziehen, und zwischen
den beiden Buchsen dort mit dem Multimeter gegenprüfen – es müssen ca. 5 V
anliegen.

**Klingelknopf:** ein Bein an IO15, das diagonal gegenüberliegende an die
blaue Schiene.

**Seriellen Monitor sehen**, obwohl die Kamera nicht auf dem Adapter sitzt:
zusätzlich Adapter-Buchse `U0R` an Pin `U0R` und `U0T` an `U0T` – nicht
kreuzen, das tut der Adapter schon. Dann COM-Port des Adapters wählen,
115200 Baud, RST an der Kamera drücken. Zum Hochladen die Kamera wieder ganz
auf den Adapter stecken.

GPIO4 ist die grelle Blitz-LED – die lässt du besser unbelegt. Der
Kameraknoten nutzt sie selbst als dimmbares Licht (Dashboard → „Kamera“ →
„Licht“).

### Schritt 13 – Die beiden Boards verbinden

Drei Drähte, gekreuzt (TX geht auf RX):

| ESP8266 | Richtung | ESP32-CAM |
|---|---|---|
| D4 (GPIO2, TX) | → | GPIO13 (RX) |
| D3 (GPIO0, RX) | ← | GPIO14 (TX) |
| GND | — | GND (der neben 5V!) |

Beide arbeiten mit 3,3 V, ein Pegelwandler ist nicht nötig.

> **D3 und D4 sind am NodeMCU Boot-Pins (GPIO0 und GPIO2).** Beide müssen
> beim Start HIGH sein. Das hat zwei Folgen:
>
> - D3 ist auch die FLASH-Taste. Beim Programmieren kann die Verbindung
>   stören – zieh den Draht von D3 ab, wenn ein Upload nicht anlaufen will.
> - Ist der ESP32-CAM stromlos, aber noch verbunden, kann er beide Leitungen
>   auf LOW ziehen. Dann startet der Hauptknoten nicht, sondern bleibt hängen.
>   Siehe Schritt 15, Test 6.

### Schritt 14 – Kameraknoten einrichten

Die Zugangsdaten stehen gesammelt in der Datei **`zugangsdaten.h`** im
Ordner `kameraknoten`:

- `WLAN_SSID` und `WLAN_PASSWORT`
- `DASHBOARD_PW` – das Passwort fürs Freischalten aus der Ferne
- optional `NTFY_THEMA` für Push-Meldungen aufs Handy über die App ntfy
  (siehe Abschnitt 7)

Das Repo ist privat, deshalb liegt `zugangsdaten.h` mit auf GitHub. Soll es
einmal öffentlich werden, die Datei vorher aus dem Repo nehmen und alle
Passwörter und das ntfy-Thema ändern – im Git-Verlauf stehen sie sonst
weiter.

Im Sketch `kameraknoten/kameraknoten.ino` selbst steht nur noch `FESTE_IP`,
die feste Adresse fürs Dashboard (siehe unten). Geflasht wird
`kameraknoten.ino` – **nicht** das `CameraWebServer`-Beispiel, das spricht
nicht mit dem Hauptknoten.

Im Ordner `kameraknoten` liegen damit drei Dateien: `kameraknoten.ino`,
`stream.cpp` (das Live-Bild) und `zugangsdaten.h`. Die Arduino IDE zeigt sie
als Reiter und kompiliert sie automatisch mit.

**Feste IP wählen:** Einmal mit `FESTE_IP_NUTZEN = false` flashen und
ablesen, welche Adresse das WLAN automatisch vergibt, z. B. `192.168.0.37`.
Für `FESTE_IP` die ersten drei Zahlen übernehmen und als letzte eine nehmen,
die kein anderes Gerät benutzt, z. B. `192.168.0.250`. Router, Netzmaske und
DNS holt sich der Sketch selbst. Passt `FESTE_IP` nicht zum WLAN oder kommt
mit ihr keine Verbindung zustande (Adresse schon vergeben), meldet er das im
Monitor und bleibt bei der automatischen Adresse. In einem Schul- oder
Firmennetz keine feste IP vergeben, ohne die IT zu fragen.

Flashen, Monitor auf 115200 Baud. Beim Start zeigt er die IP-Adresse:

```
Dashboard erreichbar unter: http://192.168.x.x
                      oder: http://alarmanlage.local
```

Eine der beiden Adressen im Browser öffnen. Der Kameraknoten meldet die IP
außerdem alle 10 s an den Hauptknoten, der sie in seinem Monitor anzeigt.
`alarmanlage.local` klappt unter Windows 10/11, macOS und Linux meist, auf
manchen Android-Handys nicht – dann die IP nehmen.

### Schritt 15 – Gesamttest

1. Dashboard öffnen: Das Kamerabild ist aus. „Jetzt ansehen“ drücken →
   oben links steht „Live“. Mit dem Umschalter unter dem Bild auf
   „Einzelbilder“ und zurück wechseln.
2. Zustandsanzeige stimmt mit dem überein, was der Hauptknoten im Monitor
   meldet. Löst du am Türrahmen den Alarm aus, springt sie auf ALARM.
   Ziehst du den Draht an GPIO13 ab, steht nach ein paar Sekunden „Keine
   Verbindung zur Anlage“.
3. Klingelknopf drücken → Ding-Dong am Buzzer, Meldung im Dashboard und –
   falls eingerichtet – Push aufs Handy.
4. Im Dashboard Passwort eingeben, freischalten → Anlage geht auf FREI,
   Bestätigungston. Läuft gerade ein Alarm, heißt der Knopf „Alarm
   ausschalten“ und schaltet erst nur den Alarm aus.
5. USB-Kabel vom ESP32-CAM abziehen → die Alarmanlage muss unverändert
   weiterlaufen. Das ist der wichtigste Test des ganzen Aufbaus.
6. ESP32-CAM weiter ohne Strom lassen, Link-Drähte stecken lassen, am
   Hauptknoten **Reset** drücken → er muss normal starten (`Alarmanlage
   Hauptknoten startet` im Monitor). Bleibt der Monitor leer, zieht der stromlose
   ESP32-CAM D3 oder D4 auf LOW (siehe Schritt 13). Abhilfe: beide Boards
   aus derselben Quelle versorgen, damit sie nie getrennt stromlos sind – und
   den Test dann mit dem gemeinsamen Netzteil wiederholen, mehrmals aus- und
   einschalten. Auch dann kann es hängen, wenn der ESP32-CAM beim Einschalten
   langsamer hochkommt als der NodeMCU – deshalb wirklich mehrmals testen.

---

## 7. Dashboard und Push-Meldungen

Erreichbar ist das Dashboard unter der IP, die der Kameraknoten beim Start
ausgibt, oder unter `http://alarmanlage.local` (mDNS).

### Was die Seite zeigt

- **Kamerabild** – aus, bis es klingelt oder Alarm ist. Dann geht es von
  selbst an und nach dem Klingeln (60 s, oder bis freigeschaltet wird) bzw.
  dem Alarm wieder aus. „Jetzt ansehen“ oder „Bild an“ schaltet es von Hand
  an; dann bleibt es an, bis man „Bild aus“ drückt. So läuft der Stream nur,
  wenn jemand hinschaut – das entlastet WLAN und Kamera.
- **Live / Einzelbilder** – Umschalter unter dem Bild, der Browser merkt
  sich die Wahl. „Live“ ist der MJPEG-Stream; „Einzelbilder“ holt immer das
  nächste Bild, sobald das vorige da ist. Bei schwachem WLAN oder Handy-Hotspot
  läuft „Einzelbilder“ oft flüssiger. Oben links steht, was gerade läuft.
- **Zustand** – Scharf, Freigegeben oder ALARM, alle 1,5 s aktualisiert. Der
  Hauptknoten meldet seinen Zustand alle 2 s; bleibt das 6 s lang aus, steht
  dort „Keine Verbindung zur Anlage“ statt eines veralteten Zustands.
- **Freischalten** mit Passwort. Während eines Alarms heißt der Knopf
  „Alarm ausschalten“: Der erste Druck schaltet nur den Alarm aus, die Anlage
  bleibt scharf; der zweite gibt frei. Nach 5 falschen Passwörtern ist das
  Freischalten 60 s gesperrt – wie am Tastenfeld.
- **Ereignisse** – die letzten 10: Klingel, Alarm, Freigaben, falsche
  Passwörter, Verbindung zum Hauptknoten. Mit Uhrzeit, sobald der
  Kameraknoten sie aus dem Internet geholt hat, sonst „vor 3 min“. Nach einem
  Neustart ist die Liste leer – bis auf den Grund, falls der Kameraknoten
  abgestürzt ist (siehe „Absturz“ unten).
- **Kamera** (aufklappen) – Auflösung, Kompression, Helligkeit, Kontrast,
  Sättigung, Belichtung, Lichtsituation (Weißabgleich: automatisch, sonnig,
  bewölkt, Leuchtstoff, Glühlampe), Licht über die Blitz-LED und „Bild um
  180° drehen“. Die Einstellungen gelten sofort und bleiben auch nach einem
  Neustart erhalten. „Foto speichern“ lädt das aktuelle Bild als JPEG
  herunter, „Standardwerte“ setzt alles zurück.
- **Anlage einstellen** (aufklappen) – braucht das Dashboard-Passwort, siehe
  unten.
- **Technik** (aufklappen) – Laufzeit seit dem letzten Start, Bilder pro
  Sekunde im Livebild, freier Arbeitsspeicher (RAM und PSRAM), WLAN-Stärke
  und wie die letzte Push-Meldung ausgegangen ist. Für die Fehlersuche: Fällt
  der freie Speicher über Stunden immer weiter, stimmt etwas nicht.

### Anlage einstellen

Hier lässt sich ändern, was sonst im Sketch des Hauptknotens stünde:

- **Freigabe und Alarm** – Mindest- und Höchstdauer der Freigabe sowie die
  Alarmdauer, in Sekunden. Der Hauptknoten hält die Werte in sinnvollen
  Grenzen (Mindestdauer 1–120 s, Höchstdauer bis 600 s und nie kürzer als die
  Mindestdauer, Alarm 5–600 s) und meldet zurück, was jetzt gilt.
- **PIN am Tastenfeld** – zweimal eingeben, 4 bis 8 Zeichen aus 0–9 und A–D.
  Die alte PIN zeigt das Dashboard nie an; sie liegt nur im Hauptknoten.
- **Push-Meldungen** – zeigt nur, ob ntfy eingerichtet ist.

Alles hier braucht das Dashboard-Passwort und zählt zur selben Sperre wie
das Freischalten. Steht `DASHBOARD_PW` noch auf `geheim`, warnt die Seite.

PIN und Zeiten speichert der Hauptknoten in seinem Flash, sie überleben also
einen Neustart. Die Werte im Sketch (`PIN_START`, `FREIGABE_S` …) sind nur
noch die Startwerte.

**PIN vergessen?** Den Innentaster gedrückt halten und den Hauptknoten
einschalten (oder Reset drücken). Dann gelten wieder die Startwerte aus dem
Sketch, zur Bestätigung kommt der dreistufige Ton. Wer an den Innentaster
kommt, ist ohnehin schon drin.

### Flüssiges Bild

Das Live-Bild ist ein MJPEG-Stream auf **Port 81**. Er läuft auf einem
eigenen kleinen Webserver mit eigenem Task (`stream.cpp`), damit Zustand und
Freigabe auf Port 80 nie auf das Bild warten müssen.

Wie flüssig es läuft, hängt fast nur an der Datenmenge pro Bild:

| Auflösung | Eindruck |
|---|---|
| 320 × 240 | sehr flüssig – für die Klingel reicht das oft |
| 640 × 480 | Standard, guter Kompromiss |
| 800 × 600 und mehr | schärfer, aber deutlich ruckeliger |

Mehr **Kompression** (Regler nach rechts) macht die Bilder kleiner und den
Stream flüssiger, aber unschärfer. Bei schwachem WLAN zuerst die Auflösung
senken.

**Sendeleistung:** Das Livebild ist fast reiner Sendebetrieb – die Kamera
schickt, der Browser empfängt. Mit weniger Sendeleistung kommt beim Router
ein schwächeres Signal an, er handelt eine niedrigere Datenrate aus, und
Pakete müssen öfter wiederholt werden. Das Bild ruckelt dann oder lädt gar
nicht. Eine Zeit lang stand `WLAN_SENDELEISTUNG` auf 13 dBm (ein Viertel der
Leistung), um Unterspannung zu vermeiden – genau ab da ruckelte das Bild.
Jetzt steht sie wieder auf 19,5 dBm; Unterspannung behebt man an der
Stromversorgung (Abschnitt 4).

**Wie das Livebild angezeigt wird:** Das `<img>`-Element zeigt den
MJPEG-Stream direkt an, Zerlegen und Dekodieren übernimmt der Browser. Das
ist am schnellsten und kommt auch mit großen, langsam eintreffenden Bildern
zurecht. Eine frühere Fassung hat den Stream per JavaScript selbst zerlegt
und jedes Bild verworfen, das länger als 5 s brauchte – bei schwachem WLAN
kam so nie ein Bild an. Oben links steht, wie viele Bilder pro Sekunde
gerade ankommen, z. B. `Live · 8.5 B/s`.

320 × 240 ist die kleinste Stufe. 160 × 120 gibt es nicht mehr: Darauf ist
niemand zu erkennen, und beim Umstellen darauf ist die Kamera im Test
abgestürzt. Der Stream schickt höchstens 20 Bilder pro Sekunde – bei kleiner
Auflösung würde die Kamera sonst so viele liefern, dass WLAN und Prozessor
dauernd voll ausgelastet sind und das Board mehr Strom zieht.

**Absturz:** Startet der Kameraknoten nach einem Absturz, einem Watchdog
oder einem Spannungseinbruch neu, setzt er alle Kamera-Einstellungen auf den
Standard zurück – auch das Licht. Sonst würde eine Einstellung, die den
Absturz auslöst, ihn bei jedem Start wiederholen. Unter „Ereignisse“ steht
dann z. B. `Neustart (Unterspannung), Kamera auf Standard`:

| Grund | Bedeutung |
|---|---|
| `Unterspannung` | Brownout – die Stromversorgung bricht ein, siehe Abschnitt 4 und Fehlersuche |
| `Absturz` | Programmfehler – Monitor mitlaufen lassen, die Fehlermeldung (`Guru Meditation Error …`) zeigt die Stelle |
| `Watchdog` | ein Task hing zu lange – ebenfalls die Ausgabe im Monitor sichern |
| `Kamera hing` | die Kamera hat keine Bilder mehr geliefert, der Kameraknoten hat sich selbst neu gestartet (siehe unten) |
| `WLAN weg` | das WLAN war 5 Minuten am Stück weg, der Kameraknoten hat sich als letzter Ausweg neu gestartet. Die Kamera-Einstellungen bleiben dabei, es steht nur `Neustart (WLAN weg)` |

**Licht:** Die Blitz-LED zieht bei voller Helligkeit über 100 mA. Zusammen
mit den Stromspitzen des WLAN-Senders kann das die Spannung einbrechen
lassen. Deshalb geht der Regler nur bis 60 % (`LICHT_MAX_PROZENT` in
`kameraknoten.ino`); mit einem kräftigen Netzteil darf der Wert auf 100.

**Einfrieren:** Drei Dinge sorgen dafür, dass das Bild nicht mehr dauerhaft
stehen bleibt:

1. **WLAN-Energiesparen ist aus** (`WiFi.setSleep(false)`). Mit Energiesparen
   legt sich das Funkmodul zwischendurch schlafen, der Stream stockt und
   reißt nach einer Weile ab. Das Espressif-Beispiel `CameraWebServer`
   schaltet es aus demselben Grund ab. Der ESP32-CAM zieht dadurch etwas mehr
   Strom.
2. **Die Seite verbindet sich neu.** Jeder Stream trägt eine Kennung
   (`/stream?t=…`). Der Kameraknoten meldet unter `/status`, welcher Stream
   gerade läuft und wie alt dessen letztes Bild ist. Kommt 8 s lang kein
   Bild oder ist der Stream beendet, baut die Seite die Verbindung neu auf –
   oben links steht kurz „Verbinde …“. Liegt der Tab im Hintergrund
   (anderes Fenster, Handy gesperrt), beendet die Seite den Stream und
   startet ihn wieder, sobald man hinschaut.
3. **Der Kameraknoten überwacht die Kamera.** Liefert sie dreimal in Folge
   kein Bild oder hängt ein Abruf länger als 15 s, startet er sich neu. Danach
   steht `Neustart (Kamera hing), Kamera auf Standard` unter „Ereignisse“.
   Die Alarmanlage selbst läuft auf dem Hauptknoten ungestört weiter.

**Ruckeln bei kleinen Bildern:** Ein Bild geht in mehreren kleinen Paketen
raus. Normalerweise wartet jedes Paket auf die Bestätigung des vorigen
(Nagle-Algorithmus), und die schickt der Browser oft erst nach bis zu
200 ms – dann kommen gerade kleine, stark komprimierte Bilder nur stockend
an. Der Stream schaltet das ab (`TCP_NODELAY` in `stream.cpp`) und schickt
Trennlinie und Kopf jedes Bildes in einem Stück.

Streamen kann immer nur **ein** Browser gleichzeitig. Ein zweiter merkt an
der Kennung, dass ein anderer Stream läuft, und bekommt nach etwa 8 s
automatisch Einzelbilder – oben links steht dann „Einzelbilder“. Das ist
langsamer, aber er sieht etwas. Sobald der erste Browser das Dashboard
schließt oder in den Hintergrund legt, wechselt der zweite innerhalb von
etwa 20 s auf „Live“. Steht bei euch dauernd „Einzelbilder“, hat oft noch ein
anderes Handy oder ein zweiter Tab das Dashboard offen.

### WLAN und Handy-Hotspot

Oben rechts im Bild steht die Signalstärke, z. B. `WLAN mittel (-71 dBm)`.
Ab etwa −75 dBm („schwach“) reißt die Verbindung leicht ab – die
Leiterplatten-Antenne des ESP32-CAM ist klein. Der ESP32-CAM sendet mit
voller Leistung (`WLAN_SENDELEISTUNG`, siehe Abschnitt 4); steht dort oft
„schwach“, Router bzw. Handy näher legen oder die Kamera anders ausrichten.

Trennt das WLAN die Verbindung, steht der Grund unter „Ereignisse“, z. B.
`WLAN weg: Signal verloren (200), zuletzt -79 dBm`, und sobald sie wieder
steht `WLAN wieder da nach 8 s`. Der Kameraknoten versucht es alle 15 s
selbst neu. Bleibt das WLAN 5 Minuten am Stück weg (`WLAN_NEUSTART_MS`),
startet er sich neu – das fängt Zustände ab, aus denen sich der WLAN-Teil
nicht mehr von selbst erholt. Danach steht `Neustart (WLAN weg)` unter
„Ereignisse“.

| Grund | Bedeutung |
|---|---|
| `Signal verloren (200)` | zu weit weg oder gestört – Handy bzw. Router näher heran |
| `Hotspot nicht gefunden (201)` | Hotspot aus, auf 5 GHz umgestellt oder außer Reichweite |
| `Hotspot hat getrennt (3)` | das Handy hat den Hotspot abgeschaltet oder den ESP rausgeworfen – Zeitlimit, Akku-Sparmodus |
| `wegen Inaktivität getrennt (4)` | das Handy hält den ESP für untätig – Energiesparen am Handy abschalten |
| `Anmeldung fehlgeschlagen` | Passwort falsch oder Verschlüsselung passt nicht (nur WPA3) |

Fehlt so ein Eintrag und steht stattdessen `Kameraknoten gestartet`,
`Neustart (Unterspannung)` oder `Neustart (Kamera hing)` in der Liste, war es
keine WLAN-Trennung, sondern ein Neustart – dann siehe „Absturz“ und
„Einfrieren“ oben.

**Mit einem Handy-Hotspot:**

- Der ESP32 kann nur **2,4 GHz**. iPhone: *Persönlicher Hotspot →
  Maximale Kompatibilität* einschalten. Android: Band *2,4 GHz* wählen und
  als Sicherheit *WPA2* statt nur WPA3.
- Am Handy das **automatische Abschalten** des Hotspots („Zeitlimit“,
  „Hotspot automatisch ausschalten“) und den **Energiesparmodus** abschalten.
- Das Handy nicht weiter als ein paar Meter vom Türrahmen weglegen.
- **Die feste IP gilt im Hotspot nicht:** Hotspots vergeben eigene Adressen
  (iPhone `172.20.10.x`, Android wechselnd), `FESTE_IP` passt dann nicht und
  der Kameraknoten bleibt bei der automatischen Adresse. Sie steht im
  Monitor und in der Geräteliste des Hotspots; oft geht auch
  `http://alarmanlage.local`.

### Adressen

| Adresse | Zweck |
|---|---|
| `/` | die Bedienseite |
| `:81/stream` | Live-Bild (MJPEG) |
| `/capture` | ein einzelnes JPEG |
| `/status` | Zustand, Verbindung, Klingel, Ereignisse und Technik-Werte als JSON |
| `/freigeben` | Freigabe bzw. Alarm aus (POST, Feld `pw`) |
| `/kamera` | Kamera-Einstellungen lesen (GET) oder ändern (POST: `aufloesung`, `qualitaet`, `helligkeit`, `kontrast`, `saettigung`, `belichtung`, `lichtsituation`, `licht`, `gedreht`, oder `standard`) |
| `/einstellungen` | geltende Zeiten und ob ntfy eingerichtet ist (GET) |
| `/zeiten` | Freigabe- und Alarmzeiten ändern (POST: `pw`, `mind`, `hoechst`, `alarm`) |
| `/pin` | PIN am Tastenfeld ändern (POST: `pw`, `pin`) |

Das Passwort geht per POST und landet so nicht in der Adresszeile oder im
Browserverlauf.

### Push-Meldungen aufs Handy

Der Kameraknoten schickt über die App **ntfy** (Server `ntfy.sh`) eine
Meldung,

- wenn jemand klingelt – mit Foto, höchstens eine pro 15 s,
- bei Alarm – mit Foto, als dringende Meldung,
- wenn der Hauptknoten nicht mehr antwortet – als Text.

Jede Meldung enthält die Uhrzeit. **Antippen öffnet das Dashboard** – das
klappt im eigenen WLAN, von unterwegs nur über einen Tunnel (siehe
Abschnitt 10). E-Mail ist absichtlich nicht dabei: Sie braucht ein Mailkonto
mit App-Passwort und eine zusätzliche Bibliothek, kommt oft mit Verzögerung
an und ist für ein schnelles „Es klingelt“ der schlechteste Weg.

**Einrichten** – kein Konto, kein Token nötig:

1. App **„ntfy“** aufs Handy laden (Android: Play Store oder F-Droid,
   iPhone: App Store; kostenlos).
2. In der App auf **+** tippen und das Thema aus `zugangsdaten.h` abonnieren,
   also den Wert von `NTFY_THEMA` (z. B. `alarmanlage-…`). Server bleibt
   `ntfy.sh`. Mehrere Personen abonnieren einfach dasselbe Thema.
3. Eigenes Thema gewünscht: einen **langen, zufälligen Namen** ausdenken,
   bei `NTFY_THEMA` eintragen und in der App abonnieren. **Der Name ist das
   einzige Geheimnis** – wer ihn kennt, liest mit. Also nicht einfach
   `alarmanlage` nehmen.

Flashen, dann steht im Monitor `Push aktiv: ntfy, Thema …`. Zum Prüfen
einmal den Klingelknopf drücken – ein paar Sekunden später ist die Meldung
mit Foto auf dem Handy, und im Monitor steht `Push "Es hat geklingelt":
gesendet`. Schlägt eine Meldung fehl, steht das unter „Ereignisse“, mit dem
Fehlercode von ntfy. Wie die letzte Meldung ausgegangen ist, zeigt auch
„Technik“ im Dashboard.

Push braucht Internet. Fällt es aus, laufen Anlage und Dashboard weiter,
nur die Meldungen kommen nicht an.

> **Das Thema nur in ein privates Repo** – genau wie das WLAN-Passwort. Es
> steht in `zugangsdaten.h`; vor einem Veröffentlichen die Datei entfernen
> und ein neues Thema wählen (in der App das alte abbestellen, das neue
> abonnieren). Wer das Thema kennt, kann mitlesen und selbst Meldungen
> schicken.

---

## 8. Was du im Code anpassen kannst

### Hauptknoten

Die ersten vier sind nur Startwerte – im Dashboard unter „Anlage
einstellen“ geändert, gilt der dort gespeicherte Wert (siehe Abschnitt 7).

| Einstellung | Bedeutung |
|---|---|
| `PIN_START` | Start-PIN, Standard `1234` |
| `FREIGABE_S` | Start-Mindestdauer der Freigabe, Standard 5 s |
| `FREIGABE_MAX_S` | Start-Höchstdauer der Freigabe, Standard 20 s |
| `ALARM_S` | Start-Alarmdauer, Standard 15 s |
| `SCHWELLE_CM` | wie stark der Abstand fallen muss, Standard 15 |
| `TREFFER_NOETIG` | wie viele Messungen in Folge kürzer sein müssen, Standard 2 |
| `FREI_RUHE_MS` | wie lange der Durchgang nach der Mindestdauer frei sein muss, bis wieder scharf, Standard 2 s |
| `KLINGEL_DING_HZ` / `KLINGEL_DONG_HZ` | Tonhöhen des Ding-Dong, Standard 659 und 523 Hz; 0 = ohne Tonhöhe |
| `FREI_TICK_MS` / `FREI_TICK_PAUSE_MS` | Freizeichen: Länge eines Ticks und Pause dazwischen, Standard 30 ms und 1 s; `FREI_TICK_MS = 0` schaltet es ab |
| `BUZZER_LEISE_PWM` | Lautstärke des Ticks (1–1023), Standard 80 |
| `PASSIV_HZ` | 0 bei aktivem Buzzer; bei passivem die Tonhöhe fürs Piepen, z. B. 2000 |
| `STOERUNG_MS` | wie lange ein Sensor ohne Echo sein darf, bis es Alarm gibt, Standard 3 s |
| `MAX_FEHLVERSUCHE` | Fehlversuche bis zur Sperre, Standard 5 |
| `SPERRE_MS` | Sperrdauer, Standard 60 s |
| `ADR_KEYPAD` / `ADR_IO` | I2C-Adressen der Expander |

### Kameraknoten

In `zugangsdaten.h`:

| Einstellung | Bedeutung |
|---|---|
| `WLAN_SSID` / `WLAN_PASSWORT` | Zugangsdaten |
| `DASHBOARD_PW` | Passwort fürs Freischalten – lang wählen, nicht `geheim` lassen |
| `NTFY_THEMA` | Push über ntfy; leer = aus (siehe Abschnitt 7) |

In `kameraknoten.ino`:

| Einstellung | Bedeutung |
|---|---|
| `PW_MAX_FEHLVERSUCHE` / `PW_SPERRE_MS` | falsche Passwörter bis zur Sperre und deren Dauer, Standard 5 und 60 s |
| `MDNS_NAME` | Name im Netz, Standard `alarmanlage` → `http://alarmanlage.local` |
| `FESTE_IP_NUTZEN` / `FESTE_IP` | feste Adresse fürs Dashboard; muss im Netz des WLANs liegen, sonst bleibt es bei der automatisch vergebenen |
| `WLAN_SENDELEISTUNG` | Sendeleistung, Standard `WIFI_POWER_19_5dBm` (volle Leistung, wie ab Werk); weniger = kleinere Stromspitzen, aber weniger Reichweite und ein ruckeligeres Livebild |
| `KLINGEL_ANZEIGE_MS` | wie lange das Klingeln im Dashboard steht |
| `PUSH_KLINGEL_PAUSE_MS` | höchstens eine Klingel-Meldung pro …, Standard 15 s |
| `ZEITZONE` | für die Uhrzeit in Ereignissen und Push, Standard Deutschland |
| `XCLK_HZ` | Takt der Kamera, Standard 20 MHz; bei Bildstreifen oder Aussetzern 16 MHz |
| `LICHT_MAX_PROZENT` | höchste Helligkeit der Blitz-LED im Dashboard, Standard 60 % |
| `WLAN_NEUSTART_MS` | so lange ganz ohne WLAN, dann Neustart, Standard 5 min |

Auflösung, Kompression, Bildwerte, Licht und Bilddrehung stellst du im
Dashboard ein, nicht im Code.

---

## 9. Fehlersuche

| Symptom | Ursache |
|---|---|
| Expander nicht gefunden | Adresse falsch oder Kabel nicht gesteckt – Startausgabe des Hauptknotens prüfen, Werte bei `ADR_KEYPAD`/`ADR_IO` eintragen. Ein fertiger I2C-Scanner findet hier nichts, siehe Schritt 4 |
| ESP stirbt oder verhält sich wirr | Expander an 5 V statt 3,3 V – dann liegen 5 V auf dem I2C-Bus |
| Sensoren zeigen −1 oder Unsinn | GND nicht durchverbunden, oder Sensor bekommt nur 3,3 V statt 5 V |
| Ständiger Fehlalarm | `SCHWELLE_CM` erhöhen (z. B. 25), oder ein Sensor zeigt auf etwas Bewegliches |
| Alarm löst nie aus | Grundlinie wurde gemessen, während etwas im Weg stand – frei räumen, Reset |
| Beim Start `Sensor x: KEIN ECHO - wird NICHT ueberwacht` | Sensor falsch verkabelt oder Gegenseite schluckt den Schall – prüfen, Reset |
| Alarm, im Monitor `seit 3 s kein Echo` | Sensor abgedeckt, Kabel locker oder Sensor verrutscht |
| Keypad meldet falsche Tasten | `zeilenPins` und `spaltenPins` im Sketch tauschen |
| Buzzer stumm oder klickt nur | Passiver Buzzer – `PASSIV_HZ` auf z. B. 2000 setzen |
| Ticken bei FREI zu laut oder zu leise | `BUZZER_LEISE_PWM` bzw. `FREI_TICK_MS` ändern; `FREI_TICK_MS = 0` schaltet es ab |
| Ding-Dong klingt schräg | aktiver Buzzer kann eigentlich nur einen Ton – `KLINGEL_DING_HZ` und `KLINGEL_DONG_HZ` auf 0 oder passiven Buzzer nehmen |
| Anlage springt nach der Freigabe sofort wieder auf SCHARF | alter Sketch-Stand – aktuellen `alarmanlage_hauptknoten.ino` flashen |
| Kamera läuft auf dem Adapter, einzeln verkabelt aber nicht (Monitor leer, IP nicht erreichbar) | falscher GND-Pin – nur den GND neben 5V benutzen; Kabel auf IO12 statt IO13; Adapter-Buchsen spiegelverkehrt gesteckt – siehe Schritt 12 |
| Kamerabild schwarz, `Camera probe failed` | Flachbandkabel sitzt nicht richtig – Stecker öffnen, neu einschieben |
| `Brownout detector was triggered` bzw. `Neustart (Unterspannung)` | Spannung bricht ein – Netzteil statt Laptop, kürzeres Kabel, kurze Drähte zum ESP32-CAM, Elko am Board, `WLAN_SENDELEISTUNG` senken; siehe Abschnitt 4 |
| Upload zu groß beim ESP32-CAM | falsches Partition Scheme, siehe 5.1 |
| Dashboard zeigt „Keine Verbindung zur Anlage“ | Hauptknoten aus, Link-Drähte nicht gekreuzt, GND der Boards nicht verbunden, oder auf dem ESP32-CAM läuft das `CameraWebServer`-Beispiel statt `kameraknoten.ino` |
| PIN vergessen | Innentaster gedrückt halten und Hauptknoten einschalten – PIN und Zeiten sind wieder die Startwerte aus dem Sketch |
| PIN im Sketch geändert, gilt aber nicht | Im Flash steht eine im Dashboard gesetzte PIN. Im Dashboard ändern oder wie bei „PIN vergessen“ zurücksetzen |
| „Keine Antwort vom Hauptknoten“ beim Speichern | Der Befehl kommt nicht an: Kabel GPIO14 → D3 prüfen (diese Richtung braucht sonst nur die Freigabe aus dem Dashboard), oder auf dem ESP8266 läuft noch ein alter Sketch-Stand |
| Beim Kompilieren: `streamStarten` nicht gefunden | `stream.cpp` fehlt im Ordner `kameraknoten` |
| Ereignis `Neustart (…), Kamera auf Standard` | der Kameraknoten ist abgestürzt; der Grund steht in Klammern, siehe Abschnitt 7 „Absturz“ |
| Dashboard zeigt „Einzelbilder“ statt „Live“ | ein anderer Browser oder Tab streamt schon – schließen, nach spätestens 20 s kommt „Live“; sonst wird Port 81 im Netz blockiert |
| Bild ruckelt | unter dem Bild auf „Einzelbilder“ umschalten; unter „Kamera“ kleinere Auflösung oder mehr Kompression; Signalstärke oben rechts prüfen |
| Livebild ruckelt stark oder lädt nicht | unter „Technik“ Bilder/s und WLAN-Stärke ansehen: unter −75 dBm Router näher; `WLAN_SENDELEISTUNG` muss auf `WIFI_POWER_19_5dBm` stehen; unter „Kamera“ Auflösung prüfen (über 800 × 600 wird es zäh) oder „Standardwerte“ drücken; anderen Tab bzw. anderes Handy mit offenem Dashboard schließen |
| Bild zu dunkel, zu hell oder farbstichig | unter „Kamera“ Helligkeit, Belichtung oder Lichtsituation anpassen; nachts das Licht einschalten; „Standardwerte“ setzt alles zurück |
| `Neustart (Unterspannung)`, seit das Licht an ist | Licht im Dashboard herunterdrehen oder ein kräftigeres Netzteil nehmen |
| Bild geht beim Klingeln nicht an | Das Dashboard muss offen sein – es merkt das Klingeln beim nächsten Abruf (alle 1,5 s). Bei geschlossenem Dashboard kommt nur die ntfy-Meldung mit Foto |
| Bild friert ein, oben links steht oft „Verbinde neu …“ | WLAN zu schwach oder gestört – Kamera näher an den Router, kleinere Auflösung; steht unter „Ereignisse“ `Kamera hing` oder `Unterspannung`, siehe Abschnitt 7 „Einfrieren“ |
| Kamera fliegt aus dem WLAN bzw. Hotspot | Grund unter „Ereignisse“ (`WLAN weg: …`) und Signalstärke oben rechts im Bild ansehen – siehe Abschnitt 7 „WLAN und Handy-Hotspot“ |
| Dashboard im Hotspot nicht unter der festen IP erreichbar | Hotspots haben ein eigenes Netz, die feste IP greift dort nicht – Adresse aus dem Monitor oder der Geräteliste des Hotspots nehmen |
| Push kommt nicht an | Monitor zeigt `Push "…": gesendet`, aber nichts auf dem Handy: in der App genau das Thema aus `NTFY_THEMA` abonniert? Akku-Optimierung für ntfy ausschalten. Monitor zeigt `Push "…": FEHLER (…)`: negative Zahl = `ntfy.sh` nicht erreichbar (Internet prüfen), `429` = zu viele Meldungen, kurz warten; ohne Internet geht kein Push |
| Ereignisse ohne Uhrzeit, nur „vor … min“ | Kameraknoten kommt nicht ins Internet (NTP) – Dashboard geht trotzdem |
| Upload am ESP8266 startet nicht | Buzzer-Kabel von RX und Draht von D3 abziehen |
| Hauptknoten startet nicht, solange die Kamera aus ist | stromloser ESP32-CAM zieht D3 oder D4 auf LOW – siehe Schritt 15, Test 6 |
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
  auslesen kann, hat sie. Ein Hash hilft bei 4 Stellen nicht: Die 10.000
  Möglichkeiten sind in Millisekunden durchgerechnet. Der eigentliche Schutz
  ist, dass der Hauptknoten innen sitzt – wer ihn ausbauen kann, ist schon
  drin.
- Am Tastenfeld gehen 5 Versuche pro Minute. Eine 4-stellige PIN ist so im
  Schnitt nach rund 17 Stunden erraten, falls jemand so lange ungestört
  probieren kann.
- Das Dashboard-Passwort steht ebenfalls im Klartext im Code.
- Das Kamerabild sieht jeder im WLAN, ohne Passwort, und die
  Kamera-Einstellungen (auch das Licht) kann jeder im WLAN ändern. Nur
  Freischalten, PIN und Zeiten sind geschützt.
- Der Buzzer ist ein Signalgeber, keine Sirene. Zur Abschreckung braucht es
  100 dB+ über Relais oder MOSFET.
- Bei Stromausfall ist die Anlage aus.
- Ultraschall reagiert auf Temperatur. Bei starken Schwankungen im
  Außenbereich driftet die Grundlinie.
- Der Außenkasten ist nicht gegen Abreißen gesichert.
- Es wird nichts dauerhaft aufgezeichnet. Die Ereignisliste hält die
  letzten 10 Einträge bis zum Neustart; Fotos gibt es nur in den
  Push-Meldungen.
- Push-Meldungen prüfen das Zertifikat des Servers nicht
  (`setInsecure()`). Verschlüsselt ist die Verbindung trotzdem, aber jemand,
  der sich gezielt dazwischenschaltet, könnte mitlesen. Für ein
  Funktionsmuster vertretbar, für eine echte Anlage nicht.
- Das ntfy-Thema steht im Klartext in `zugangsdaten.h` und damit auch im
  Flash des ESP32-CAM. Wer es kennt, liest mit. Fotos liegen bei `ntfy.sh`
  ein paar Stunden zum Abruf bereit.
- Das Live-Bild kann immer nur ein Browser gleichzeitig streamen.

---

## 11. Ausbaustufen

1. **Zugriff von unterwegs** über WireGuard oder Tailscale statt
   Portweiterleitung.
2. **Wachsende Sperre am Tastenfeld** – nach jeder weiteren Sperre doppelt
   so lange warten, dazu eine längere PIN. Das macht Durchprobieren
   aussichtslos.
3. **Sabotageschutz** – GY-521 in den Außenkasten. Am Hauptknoten sind alle
   Pins belegt, aber am I2C-Bus ist Platz: der MPU-6050 hängt sich einfach
   mit dazu (Adresse 0x68).
4. **Richtige Sirene** über ein Relaismodul.
5. **Bilder speichern** bei Klingeln oder Alarm – der ESP32-CAM hat einen
   SD-Slot. Achtung: dann sind GPIO13, 14 und 15 belegt, die Link-Leitungen
   müssten umziehen.
6. **Türkontakt** mit der IR-Reflexlichtschranke, damit die Anlage weiß, ob
   die Tür überhaupt zu ist.
7. **Ereignisse dauerhaft speichern** – bisher hält das Dashboard die
   letzten 10 nur bis zum Neustart. Im Flash des ESP32-CAM ist Platz; für
   die Uhrzeit ohne Internet käme die DS1307 zum Einsatz.
8. **Status-LED** innen: Am zweiten Expander sind P2 bis P7 noch frei. Eine
   LED mit Vorwiderstand gegen 3,3 V, die bei FREI leuchtet und bei ALARM
   blinkt – das 3D-Modell der Innenseite hat sie schon.
9. **Nachtmodus** – zu einer Uhrzeit das Freizeichen und die Klingel am
   Buzzer stumm schalten, Push aber weiter senden.
10. **Gäste-PIN** – eine zweite PIN, die nur zu bestimmten Zeiten gilt oder
    sich nach einmaliger Benutzung selbst löscht.
11. **Notstrom** – eine Powerbank mit Durchladefunktion zwischen Netzteil
    und Anlage überbrückt Stromausfälle.

---

## 12. Dateien

Alles Aktuelle liegt im Ordner `neu`:

| Datei | Inhalt |
|---|---|
| `alarmanlage_hauptknoten/alarmanlage_hauptknoten.ino` | Sketch für den ESP8266 – Sensoren, Keypad, Alarmlogik |
| `kameraknoten/kameraknoten.ino` | Sketch für den ESP32-CAM – Kamera, Klingel, Dashboard, Push |
| `kameraknoten/stream.cpp` | gehört zum Kameraknoten: Live-Bild auf Port 81 |
| `kameraknoten/zugangsdaten.h` | gehört zum Kameraknoten: WLAN, Dashboard-Passwort, Push – nur im privaten Repo |
| `anleitung.md` | Kurzfassung der Verkabelung |
| `steckanleitung.md` | Steckanleitung, Kabel für Kabel |
| `projektdokumentation.md` | dieses Dokument |

Außerhalb von `neu`:

| Datei / Ordner | Inhalt |
|---|---|
| `README.md` | Überblick fürs GitHub-Repo mit Diagrammen und 3D-Modellen |
| `docs/` | Renderings und STL-Modelle, dazu das Python-Skript, das sie erzeugt |
| `CameraWebServerScript/` | Espressif-Beispiel, nur für den Kameratest in Schritt 2 |

Die alte Variante mit zwei ESP8266 und ESP-NOW, das Archiv und die
Cirkit-Pläne sind gelöscht und stehen nur noch im Git-Verlauf. Die
ESP-NOW-Variante lohnt sich nur, falls Außenkasten und Türrahmen doch weiter
auseinanderliegen als etwa ein Meter – dann wird I2C unzuverlässig und eine
Zwei-Board-Lösung mit Funk ist der bessere Weg.
