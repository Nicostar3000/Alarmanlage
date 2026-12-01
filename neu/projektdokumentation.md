# Alarmanlage – Projektdokumentation

Nico Arndt, Mats Packruhn · Klasse AIFS51 · Lernfeld 7 – Cyber-Physische Systeme

Stand: 17. November 2026

Diese Datei ist die ausführliche Bau- und Betriebsanleitung. Die
Projektdokumentation für die Abgabe liegt im Ordner `abgabe`.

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
| Anlage scharf, jemand geht durch | Alarm, schnelles Piepen, bis jemand freigibt |
| Richtige PIN eingegeben | Bestätigungston, Anlage geht auf FREI |
| Zustand FREI | langsames Piepen – erinnert daran, dass gerade nicht überwacht wird |
| Während FREI geht jemand durch | sobald der Durchgang danach 2 s frei ist, wieder SCHARF |
| Freigabe wird nicht genutzt | nach 20 s wieder SCHARF |
| Innentaster gedrückt | wie richtige PIN |
| 5× falsche PIN | Tastenfeld 60 s gesperrt |
| Ein Sensor hat beim Start kein Echo | Meldung `KEIN ECHO` im Monitor |
| Freigabe während ALARM (PIN, Taster oder Dashboard) | Alarm aus, Anlage geht direkt auf FREI |
| Klingelknopf gedrückt | dreifacher Ton am Buzzer, Hinweis im Dashboard, Push mit Foto aufs Handy |
| Alarm | zusätzlich Push mit Foto aufs Handy |
| Hauptknoten antwortet nicht mehr | Dashboard zeigt „Anlage nicht verbunden“, Push-Warnung aufs Handy |
| Im Dashboard freigeschaltet | wie richtige PIN |

### Aufbau: zwei Knoten mit klarer Rollenverteilung

**Hauptknoten (ESP8266).** Sensoren, Tastenfeld, Buzzer, Innentaster. Hier
liegt die komplette Alarmlogik.

**Kameraknoten (ESP32-CAM).** Kamera, Klingelknopf, Webdashboard,
Push-Meldungen über die App ntfy.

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
| PCF8574-Portexpander | 2 | Tastenfeld; Innentaster (dritter Reserve) |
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
steht `Brownout detector was triggered`, und der Kameraknoten startet immer
wieder neu – im Dashboard steht dann zwischendurch „Kamera nicht erreichbar“.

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
5. Die Blitz-LED („Licht“ im Dashboard) aus lassen – sie zieht bei voller
   Helligkeit zusätzlich über 100 mA.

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
| Kameraknoten | AI Thinker ESP32-CAM | Partition Scheme: **Huge APP (3MB No OTA/1MB SPIFFS)**, PSRAM: **Enabled** |

Ohne das richtige Partition Scheme passt der Kamera-Sketch nicht in den
Flash und der Upload bricht mit einer Größenmeldung ab. Ohne PSRAM (4 MB
externer Zusatzspeicher auf dem ESP32-CAM) reicht der Speicher nur für
Bilder bis 800 × 600 und einen einzigen Bildpuffer.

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

Der Buzzer hängt **direkt am NodeMCU**, der Innentaster an **Expander #2**:

| Anschluss | Ziel |
|---|---|
| Buzzer `S` | NodeMCU `RX` (GPIO3) |
| Buzzer `+` (Mitte) | 3V3 |
| Buzzer `−` | GND |
| Innentaster | Expander #2 `P1` |

`P0` von Expander #2 bleibt frei.

Innentaster: ein Bein an P1, das andere an GND. Der 4-polige Taster hat
intern zwei fest verbundene Paare – nimm zwei **diagonal**
gegenüberliegende Beine, dann liegst du garantiert richtig.

Der Sketch schaltet den Buzzer ein, indem er `RX` auf **HIGH** legt. Alle
anderen GPIOs sind durch Sensoren, I2C und die Verbindung zur Kamera belegt.
`RX` ist frei, weil der serielle Monitor nur sendet: `setup()` schaltet den
Buzzer zuerst aus und öffnet `Serial` dann mit `SERIAL_TX_ONLY`. Mit einem
normalen `Serial.begin()` würde der USB-Wandler `RX` auf HIGH ziehen, und der
Buzzer tönte dauerhaft.

> **Vor jedem Upload den Draht an `RX` abziehen.** Beim Hochladen benutzt der
> Programmer diesen Pin – mit dem Buzzer dran schlägt der Upload fehl.

Der Sketch setzt einen **aktiven** Buzzer voraus (KY-012, piept von selbst).
Ein passiver Buzzer braucht eine Wechselspannung in der gewünschten Tonhöhe –
die erzeugt der Sketch nicht. Die verschiedenen Signale unterscheiden sich
deshalb nicht in der Tonhöhe, sondern im Piepmuster.

### Schritt 7 – Zwischentest Bedienung

`alarmanlage_hauptknoten.ino` flashen, Monitor auf 115200 Baud. Die Sensoren
fehlen noch, die Grundlinienmessung meldet deshalb für alle vier
`KEIN ECHO` – egal.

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

Der Sketch misst **reihum**: alle 50 ms einen Sensor (`MESS_INTERVALL_MS`),
jeden einzelnen also alle 200 ms. Ein HC-SR04 braucht nach jeder Messung rund
60 ms, bis sein Nachhall abgeklungen ist – so stört kein Sensor das Echo eines
anderen. Auf ein Echo wartet `pulseIn()` höchstens 12 ms
(`ECHO_TIMEOUT_US`), das entspricht gut 2 m Reichweite und hält den
Programmablauf flüssig.

**Plausibilisierung:** Ein Sensor wechselt erst auf „belegt“ (oder zurück auf
„frei“), wenn zwei Messungen hintereinander übereinstimmen (`BESTAETIGUNGEN`).
Ein einzelnes Streuecho ändert nichts – dasselbe Prinzip wie das Entprellen
eines Tasters. Alarm kommt damit spätestens 0,4 s nach dem Betreten der
Messlinie.

**Physik dahinter:** Der Sensor misst die Laufzeit des Schalls hin und
zurück: s = v · t / 2. Mit v = 343 m/s bei 20 °C ergibt sich
s [cm] = t [µs] / 58. Die Schallgeschwindigkeit hängt von der Temperatur ab
(v ≈ 331,3 + 0,606 · T m/s); zwischen 0 und 30 °C schwankt sie um rund
6 %, bei 90 cm also um etwa 5 cm. Die Auslöseschwelle von 15 cm liegt
bewusst darüber.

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
3. Hand in den Durchgang → schnelles Alarm-Piepen (Monitor: `>> ALARM`).
   Der Alarm hört nicht von selbst auf.
4. `1234#` → Bestätigungston, Anlage geht auf FREI, langsames Piepen. Das
   schaltet auch einen laufenden Alarm aus – nur so endet er.
5. Durchlaufen → kein Alarm. Ist der Durchgang danach 2 s frei, schärft die
   Anlage wieder (Monitor: `Durchgang beendet`, `>> SCHARF`).
6. Noch einmal `1234#`, aber nicht durchgehen → nach 20 s
   `Freigabe abgelaufen`, `>> SCHARF`.
7. Fünfmal eine falsche PIN → Tastenfeld ist 60 s gesperrt.
8. Sabotage: Anlage scharf, einen Sensor mit der Hand direkt vor der Linse
   abdecken oder seinen Echo-Draht abziehen → nach etwa 3 s Alarm (Monitor:
   `SABOTAGE: Sensor n liefert seit 3000 ms kein Echo`).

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

GPIO4 ist die grelle Blitz-LED auf der Platine – dort nichts anschließen. Der
Sketch dimmt sie selbst („Licht“ im Dashboard).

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

Der Kameraknoten besteht aus dem Sketch `kameraknoten/kameraknoten.ino` und
der Datei `secrets.h` mit den Zugangsdaten. `secrets.h` liegt **nicht** im
Repository. Einmalig anlegen: `secrets.example.h` im selben Ordner kopieren,
die Kopie in `secrets.h` umbenennen und ausfüllen:

- `WLAN_SSID` und `WLAN_PASSWORT` – der ESP32 funkt nur im 2,4-GHz-Band
- `DASHBOARD_PW` – das Passwort fürs Freischalten aus der Ferne
- `NTFY_THEMA` – das Thema für Push-Meldungen über die App ntfy (siehe
  Abschnitt 7), leer = keine Meldungen

`secrets.h` ist in `.gitignore` eingetragen und wird nie hochgeladen. In
älteren Ständen standen die Zugangsdaten noch direkt im Sketch und damit im
Git-Verlauf. Soll das Repo einmal öffentlich werden, deshalb vorher alle
Passwörter und das ntfy-Thema ändern.

Geflasht wird `kameraknoten.ino` – **nicht** das `CameraWebServer`-Beispiel,
das spricht nicht mit dem Hauptknoten. Einstellungen in der IDE: Board
**AI Thinker ESP32-CAM**, Partition Scheme **Huge APP (3MB No OTA/1MB
SPIFFS)**, PSRAM **Enabled**. Im Ordner `kameraknoten` darf außer
`secrets.h` und `secrets.example.h` keine weitere `.cpp`- oder `.h`-Datei
liegen: Die Arduino IDE kompiliert alle `.cpp`-Dateien im Ordner mit.

Flashen, Monitor auf 115200 Baud. Beim Start erscheint unter anderem:

```
Kamera laeuft
Verbinde mit WLAN ...
Push aktiv: ntfy, Thema alarmanlage-...
Dashboard: http://192.168.x.x   oder   http://alarmanlage.local
```

Eine der beiden Adressen im Browser öffnen. Die IP vergibt der Router
automatisch (DHCP). Damit sie gleich bleibt, kann man sie im Router fest dem
ESP32-CAM zuordnen (DHCP-Reservierung). Der Kameraknoten meldet die IP
außerdem alle 10 s an den Hauptknoten, der sie in seinem Monitor anzeigt.
`alarmanlage.local` (mDNS) klappt unter Windows 10/11, macOS und Linux meist,
auf manchen Android-Handys nicht – dann die IP nehmen.

### Schritt 15 – Gesamttest

1. Dashboard öffnen: Das Livebild läuft, oben rechts im Bild stehen die
   Bilder pro Sekunde.
2. Die Zustandsanzeige stimmt mit dem überein, was der Hauptknoten im
   Monitor meldet. Löst du am Türrahmen den Alarm aus, springt sie auf ALARM.
   Ziehst du den Draht an GPIO13 ab, steht nach etwa 8 s „Anlage nicht
   verbunden“, und aufs Handy kommt „Alarmanlage nicht erreichbar“.
3. Klingelknopf drücken → dreifacher Ton am Buzzer, im Dashboard „Es hat
   geklingelt“ und – falls eingerichtet – Push mit Foto aufs Handy.
4. Im Dashboard Passwort eingeben, freischalten → Anlage geht auf FREI,
   Bestätigungston. Das geht auch während eines Alarms.
5. USB-Kabel vom ESP32-CAM abziehen → die Alarmanlage muss unverändert
   weiterlaufen. Das ist der wichtigste Test des ganzen Aufbaus.
6. ESP32-CAM weiter ohne Strom lassen, Link-Drähte stecken lassen, am
   Hauptknoten **Reset** drücken → er muss normal starten (`Alarmanlage
   Hauptknoten startet` im Monitor). Bleibt der Monitor leer, zieht der
   stromlose ESP32-CAM D3 oder D4 auf LOW (siehe Schritt 13). Abhilfe: beide
   Boards aus derselben Quelle versorgen, damit sie nie getrennt stromlos
   sind – und den Test dann mit dem gemeinsamen Netzteil wiederholen,
   mehrmals aus- und einschalten. Auch dann kann es hängen, wenn der
   ESP32-CAM beim Einschalten langsamer hochkommt als der NodeMCU – deshalb
   wirklich mehrmals testen.

---

## 7. Dashboard und Push-Meldungen

Erreichbar ist das Dashboard unter der IP, die der Kameraknoten beim Start
ausgibt, oder unter `http://alarmanlage.local` (mDNS).

### Was die Seite zeigt

- **Zustand** (oben rechts) – Scharf, Freigegeben oder ALARM, alle 2 s
  abgefragt. Der Hauptknoten meldet seinen Zustand alle 2 s (Lebenszeichen);
  bleibt das 8 s lang aus, steht dort „Anlage nicht verbunden“ statt eines
  veralteten Zustands. Antwortet das Dashboard selbst nicht, steht dort
  „Kamera nicht erreichbar“.
- **Kamerabild** – das Livebild (MJPEG) von Port 81, oben rechts die Bilder
  pro Sekunde. Reißt der Stream ab, verbindet sich die Seite nach 2,5 s neu.
  Ist der Tab verdeckt (anderes Fenster, Handy gesperrt), hält die Seite den
  Stream an und startet ihn wieder, sobald man hinschaut – das spart
  Funkbandbreite und gibt den Stream für andere Geräte frei.
- **Tür freischalten** – Passwort eingeben, „Freischalten“ drücken (oder
  Enter). Hat jemand geklingelt, steht darüber 60 s lang „Es hat
  geklingelt“. Nach 5 falschen Passwörtern ist das Freischalten 60 s
  gesperrt – wie am Tastenfeld. Antwortet der Hauptknoten nicht, sagt die
  Seite das ehrlich, statt eine Freigabe zu bestätigen, die nie ankam.
- **Bild** – Auflösung (ohne PSRAM bis 800 × 600, mit PSRAM bis
  1600 × 1200) und Qualität (10 = sehr gut bis 63 = grob). „Schnappschuss
  speichern“ lädt das aktuelle Bild als JPEG herunter, „Standardwerte“ setzt
  alle Kamerawerte zurück.
- **Einstellungen** – Helligkeit, Kontrast, Sättigung, Effekt (z. B.
  Graustufen), Weißabgleich und Lichtsituation, Belichtung und Verstärkung
  (automatisch oder von Hand), Pixelfehler- und Weißpunktkorrektur,
  Gammakorrektur, Randabdunklung, Spiegeln, Auf den Kopf, Skalierung,
  Testbild und **Licht** – die Blitz-LED, dimmbar per Pulsweitenmodulation.
- **Technik** – Auflösung, Bilder pro Sekunde, freier RAM und PSRAM,
  WLAN-Stärke in dBm und das Ergebnis der letzten Push-Meldung
  (`Push bereit`, `Push ok`, `Push Fehler …`).

Die Kamera-Einstellungen gelten sofort, werden aber **nicht gespeichert**:
Nach einem Neustart startet die Kamera wieder mit 800 × 600 und Qualität 12
(`START_GROESSE`, `START_QUALITAET`). PIN, Freigabe- und Alarmzeiten stehen
fest im Sketch des Hauptknotens und lassen sich im Dashboard nicht ändern.

### Flüssiges Bild

Der Kameraknoten betreibt **zwei Webserver auf zwei Prozessorkernen**:

| Port | Kern | Aufgabe |
|---|---|---|
| 80 | 0 | Dashboard, Zustand, Kamera-Einstellungen, Freigabe |
| 81 | 1 | ausschließlich das Livebild |

Der Grund: Ein Webserver bearbeitet seine Anfragen in genau einem Task. Ein
Stream hält seine Verbindung dauerhaft offen – liefe er auf Port 80 mit,
würde er jede weitere Anfrage blockieren, und Zustand und Freigabe
reagierten nicht mehr. Der WLAN-Stack des ESP32 läuft fest auf Kern 0; das
Livebild bekommt mit Kern 1 den zweiten Kern weitgehend für sich.

**MJPEG** (Motion JPEG) ist kein echtes Videoformat, sondern eine Folge
einzelner JPEG-Bilder in einer nie endenden HTTP-Antwort
(`multipart/x-mixed-replace`). Jeder Browser kann das ohne Zusatzsoftware
anzeigen, und der Mikrocontroller muss nichts kodieren – die Kamera liefert
die JPEG-Bilder fertig. Dafür wird jedes Bild vollständig übertragen, es gibt
keine Zwischenbildkompression wie bei H.264. Wie flüssig es läuft, hängt
deshalb fast nur an der Datenmenge pro Bild:

| Auflösung | Eindruck |
|---|---|
| 320 × 240 | sehr flüssig – für die Klingel reicht das oft |
| 640 × 480 | flüssig |
| 800 × 600 | Standard, guter Kompromiss |
| 1024 × 768 und mehr | schärfer, aber deutlich weniger Bilder pro Sekunde |

Eine höhere Zahl bei **Qualität** heißt stärkere JPEG-Kompression: Die Bilder
werden kleiner und der Stream flüssiger, aber unschärfer. Unter 10 lässt der
Sketch nicht zu, weil bei großen Auflösungen sonst der Ausgabepuffer reißt.

**Bildpuffer:** Mit PSRAM arbeitet die Kamera mit zwei Puffern im Wechsel
(Double Buffering) – während einer übertragen wird, füllt sie den anderen.
Ausgeliefert wird immer das neueste Bild (`CAMERA_GRAB_LATEST`), damit sich
bei langsamer Verbindung kein Rückstau alter Bilder bildet. Die Puffer
werden beim Start für die größte Auflösung angelegt; so passt später jede
kleinere hinein, und beim Umschalten muss nie Speicher nachgefordert werden.
Vor dem Umschalten hält der Knoten den Stream kurz an, damit der Sensor nicht
mitten in einer Aufnahme umkonfiguriert wird.

Streamen kann immer nur **ein** Browser gleichzeitig, denn der Stream-Server
hat einen einzigen Task. Ein zweiter wartet, bis der erste die Seite schließt
oder in den Hintergrund legt. Steht bei euch dauernd kein Bild, hat oft noch
ein anderes Handy oder ein zweiter Tab das Dashboard offen.

**Selbstüberwachung** – damit das Bild nicht dauerhaft stehen bleibt:

1. **WLAN-Energiesparen ist aus** (`WiFi.setSleep(false)`). Im Sparmodus legt
   sich das Funkmodul zwischen den Empfangsfenstern schlafen; das ergibt
   Antwortzeiten im dreistelligen Millisekundenbereich, der Stream stockt.
2. **Die Seite verbindet sich neu**, wenn der Stream abreißt (nach 2,5 s).
3. **Der Kameraknoten überwacht die Kamera.** Liefert sie 25-mal in Folge kein
   Bild – etwa wegen eines gelösten Flachbandkabels –, startet er sich neu.
4. **Der Kameraknoten überwacht das WLAN.** Ist es 45 s lang weg, startet er
   sich ebenfalls neu. Ein definierter Neustart ist für ein Gerät, das
   unbeaufsichtigt läuft, besser als ein stiller Ausfall.

Die Alarmanlage selbst läuft auf dem Hauptknoten bei alldem ungestört weiter.

### WLAN und Handy-Hotspot

Unter „Technik“ steht die Signalstärke, z. B. `WLAN -71 dBm`. Ab etwa
−75 dBm reißt die Verbindung leicht ab – die Leiterplatten-Antenne des
ESP32-CAM ist klein. Dann Router bzw. Handy näher legen oder die Kamera
anders ausrichten.

Der Kameraknoten verbindet sich nach einer Trennung selbst neu. Im Monitor
steht dann `WLAN verloren`; kommt es 45 s lang nicht zurück,
`WLAN kommt nicht zurueck - Neustart`.

**Mit einem Handy-Hotspot:**

- Der ESP32 kann nur **2,4 GHz**. iPhone: *Persönlicher Hotspot →
  Maximale Kompatibilität* einschalten. Android: Band *2,4 GHz* wählen und
  als Sicherheit *WPA2* statt nur WPA3.
- Am Handy das **automatische Abschalten** des Hotspots („Zeitlimit“,
  „Hotspot automatisch ausschalten“) und den **Energiesparmodus** abschalten.
- Das Handy nicht weiter als ein paar Meter vom Türrahmen weglegen.
- Hotspots vergeben eigene Adressen (iPhone `172.20.10.x`, Android
  wechselnd). Die Adresse steht im Monitor und in der Geräteliste des
  Hotspots; oft geht auch `http://alarmanlage.local`.

### Adressen

| Adresse | Zweck |
|---|---|
| `/` | die Bedienseite |
| `:81/stream` | Livebild (MJPEG) |
| `/capture` | ein einzelnes JPEG (Schnappschuss) |
| `/status` | Zustand, Verbindung, Klingel, Technik und Push als JSON |
| `/einstellungen` | alle Kamerawerte und die möglichen Auflösungen als JSON |
| `/control?var=…&val=…` | eine Kamera-Einstellung setzen |
| `/standard` | Kamera auf Standardwerte |
| `/freigeben` (POST, `pw=…` im Rumpf) | Tür freischalten |

Alle Adressen arbeiten mit GET, auch die verändernden. Für ein Gerät im
eigenen Netz hält das den Code klein; nach REST-Lehrbuch wären für
verändernde Zugriffe POST oder PUT richtig. Die Folge: Das Passwort steht
beim Freischalten in der Adresse und damit im Browserverlauf (siehe
Abschnitt 10). Alle Werte, die über `/control` ankommen, begrenzt der Sketch
vor der Übergabe an den Kameratreiber – Eingaben aus dem Netz sind
grundsätzlich als nicht vertrauenswürdig zu behandeln.

### Push-Meldungen aufs Handy

Der Kameraknoten schickt über die App **ntfy** (Server `ntfy.sh`) eine
Meldung,

| Anlass | Inhalt | Dringlichkeit |
|---|---|---|
| jemand klingelt (höchstens eine pro 15 s) | Text und Foto | hoch |
| der Hauptknoten meldet ALARM | Text und Foto | dringend |
| der Hauptknoten antwortet nicht mehr | nur Text | hoch |

**Antippen öffnet das Dashboard** – das klappt im eigenen WLAN, von unterwegs
nur über einen Tunnel (siehe Abschnitt 10). E-Mail ist absichtlich nicht
dabei: Sie braucht ein Mailkonto mit App-Passwort und eine zusätzliche
Bibliothek, kommt oft mit Verzögerung an und ist für ein schnelles „Es
klingelt“ der schlechteste Weg.

**So funktioniert ntfy:** nach dem Prinzip Veröffentlichen und Abonnieren
(publish/subscribe). Der Kameraknoten (Herausgeber) schickt die Meldung per
HTTPS an `ntfy.sh/<Thema>`, der Server (Vermittler) reicht sie an alle
Handys weiter, die dieses Thema abonniert haben (Abonnenten). Herausgeber und
Abonnent kennen sich nicht, sie vereinbaren nur den Namen des Themas. Es
braucht kein Konto und keinen Schlüssel – **der Themenname ist das einzige
Geheimnis.**

**Einrichten** – kein Konto, kein Token nötig:

1. App **„ntfy“** aufs Handy laden (Android: Play Store oder F-Droid,
   iPhone: App Store; kostenlos).
2. In der App auf **+** tippen und das Thema aus `kameraknoten.ino`
   abonnieren, also den Wert von `NTFY_THEMA` (z. B. `alarmanlage-…`). Server
   bleibt `ntfy.sh`. Mehrere Personen abonnieren einfach dasselbe Thema.
3. Eigenes Thema gewünscht: einen **langen, zufälligen Namen** ausdenken, bei
   `NTFY_THEMA` eintragen und in der App abonnieren. Wer den Namen kennt,
   liest mit – also nicht einfach `alarmanlage` nehmen.

Flashen, dann steht im Monitor `Push aktiv: ntfy, Thema …`. Zum Prüfen
einmal den Klingelknopf drücken – ein paar Sekunden später ist die Meldung
mit Foto auf dem Handy, und im Monitor steht `Push "Es hat geklingelt":
gesendet`. Wie die letzte Meldung ausgegangen ist, zeigt auch „Technik“ im
Dashboard.

**Technik dahinter:** Eine verschlüsselte Verbindung (TLS) aufzubauen und
ein Foto hochzuladen dauert ein bis drei Sekunden. Deshalb sendet ein eigener
FreeRTOS-Task: Der Rest des Programms legt nur die Art der Meldung in eine
Warteschlange (Queue) und läuft sofort weiter. Der Push-Task läuft auf Kern 0
mit niedrigster Priorität – Kern 1 bleibt dem Livebild, und auf Kern 0 haben
WLAN und Dashboard Vorrang. Das Foto wird kopiert und der Kamerapuffer sofort
zurückgegeben, damit dem Livebild während des Hochladens kein Puffer fehlt.
Mit Foto geht die Meldung per HTTP-PUT als Anhang raus, ohne Foto als POST.

Push braucht Internet. Fällt es aus, laufen Anlage und Dashboard weiter,
nur die Meldungen kommen nicht an.

---

## 8. Was du im Code anpassen kannst

### Hauptknoten

Alles steht oben im Konfigurationsblock von `alarmanlage_hauptknoten.ino`:

| Einstellung | Bedeutung |
|---|---|
| `PIN_CODE` | PIN am Tastenfeld, Standard `1234` |
| `SCHWELLE_CM` | so viel näher als die Grundlinie gilt als belegt, Standard 15 |
| `FREIGABE_MS` | so lange gilt eine ungenutzte Freigabe, Standard 20 s |
| `DURCHGANG_ENDE_MS` | so lange muss der Durchgang nach dem Durchgehen frei sein, bis wieder scharf, Standard 2 s |
| `EINGABE_TIMEOUT_MS` | angefangene PIN verfällt, Standard 5 s |
| `MAX_FEHLVERSUCHE` | Fehlversuche bis zur Sperre, Standard 5 |
| `SPERRE_MS` | Sperrdauer, Standard 60 s |
| `BESTAETIGUNGEN` | übereinstimmende Messungen in Folge, bis ein Sensor umschaltet, Standard 2; 1 schaltet die Plausibilisierung ab |
| `MESS_INTERVALL_MS` | Abstand zwischen zwei Messungen (reihum), Standard 50 ms |
| `ECHO_TIMEOUT_US` | so lange wird auf ein Echo gewartet, Standard 12 ms (≈ 2 m) |
| `SABOTAGE_MS` | so lange darf ein Sensor im Zustand SCHARF ohne gültiges Echo sein, dann Alarm, Standard 3 s; 0 = aus |
| `ADR_KEYPAD` / `ADR_IO` | I2C-Adressen der Expander, Standard `0x20` und `0x21` |

### Kameraknoten

Zugangsdaten stehen in `secrets.h`, alles andere oben im Konfigurationsblock
von `kameraknoten.ino`:

| Einstellung | Bedeutung |
|---|---|
| `WLAN_SSID` / `WLAN_PASSWORT` | Zugangsdaten (nur 2,4 GHz), in `secrets.h` |
| `DASHBOARD_PW` | Passwort fürs Freischalten – lang wählen, in `secrets.h` |
| `MDNS_NAME` | Name im Netz, Standard `alarmanlage` → `http://alarmanlage.local` |
| `NTFY_THEMA` | Thema für Push über ntfy; leer = aus (siehe Abschnitt 7), in `secrets.h` |
| `PUSH_KLINGEL_PAUSE_MS` | höchstens eine Klingel-Meldung pro …, Standard 15 s |
| `START_GROESSE` | Auflösung beim Start, Standard `FRAMESIZE_SVGA` (800 × 600) |
| `START_QUALITAET` | JPEG-Qualität beim Start, Standard 12 (10 = sehr gut … 63 = grob) |
| `XCLK_HZ` | Kameratakt, Standard 20 MHz; bei Bildstreifen oder Aussetzern 16 MHz |
| `KLINGEL_ANZEIGE_MS` | wie lange „Es hat geklingelt“ im Dashboard steht, Standard 60 s |
| `WLAN_NEUSTART_MS` | so lange ohne WLAN, dann Neustart, Standard 45 s |

Alle Bildwerte stellst du im Dashboard ein – sie gelten bis zum nächsten
Neustart.

---

## 9. Fehlersuche

| Symptom | Ursache |
|---|---|
| Expander nicht gefunden | Adresse falsch oder Kabel nicht gesteckt – Startausgabe des Hauptknotens prüfen, Werte bei `ADR_KEYPAD`/`ADR_IO` eintragen. Ein fertiger I2C-Scanner findet hier nichts, siehe Schritt 4 |
| ESP stirbt oder verhält sich wirr | Expander an 5 V statt 3,3 V – dann liegen 5 V auf dem I2C-Bus |
| Sensoren zeigen −1 oder Unsinn | GND nicht durchverbunden, oder Sensor bekommt nur 3,3 V statt 5 V |
| Ständiger Fehlalarm | `SCHWELLE_CM` erhöhen (z. B. 25), oder ein Sensor zeigt auf etwas Bewegliches |
| Alarm löst nie aus | Grundlinie wurde gemessen, während etwas im Weg stand – frei räumen, Reset |
| Beim Start `Sensor x: KEIN ECHO` | Sensor falsch verkabelt (5 V, GND, Trig an D8, Echo über den Teiler) oder die Gegenseite schluckt den Schall – prüfen, Reset |
| Keypad meldet falsche Tasten | `zeilenPins` und `spaltenPins` im Sketch tauschen |
| Buzzer stumm oder klickt nur | passiver Buzzer – der Sketch braucht einen aktiven (KY-012); oder `S` hängt nicht an `RX` des NodeMCU |
| Buzzer piept dauernd | `S` an `RX`, `+` an 3V3 und `−` an GND prüfen; läuft noch ein alter Sketch mit normalem `Serial.begin()`, liegt `RX` dauerhaft auf HIGH – aktuellen Hauptknoten-Sketch flashen |
| Innentaster reagiert nicht | Taster an P1 von Expander #2 und GND prüfen; steht im Monitor `Expander Innentaster (0x21): FEHLT`, antwortet der zweite Expander nicht |
| Anlage springt nach der Freigabe sofort wieder auf SCHARF | Jemand stand noch in der Messlinie und war 2 s danach draußen – das gilt als Durchgang. Erst freischalten, dann durchgehen |
| Kamera läuft auf dem Adapter, einzeln verkabelt aber nicht (Monitor leer, IP nicht erreichbar) | falscher GND-Pin – nur den GND neben 5V benutzen; Kabel auf IO12 statt IO13; Adapter-Buchsen spiegelverkehrt gesteckt – siehe Schritt 12 |
| Kamerabild schwarz, `Kamera-Fehler 0x…` | Flachbandkabel sitzt nicht richtig – Stecker öffnen, neu einschieben |
| `WARNUNG: Kein PSRAM gefunden` | in der IDE unter Werkzeuge PSRAM auf „Enabled“ stellen; ohne PSRAM geht es nur bis 800 × 600 |
| `Brownout detector was triggered`, Kameraknoten startet immer wieder neu | Spannung bricht ein – Netzteil statt Laptop, kürzeres Kabel, kurze Drähte zum ESP32-CAM, Elko am Board, Licht aus; siehe Abschnitt 4 |
| Upload zu groß beim ESP32-CAM | falsches Partition Scheme, siehe 5.1 |
| Beim Kompilieren: Fehler in einer `.cpp`-Datei, `bildHolen` nicht gefunden | im Ordner `kameraknoten` liegt noch eine alte `stream.cpp` – löschen, der Kameraknoten ist eine einzige Datei |
| Dashboard zeigt „Anlage nicht verbunden“ | Hauptknoten aus, Link-Drähte nicht gekreuzt, GND der Boards nicht verbunden, oder auf dem ESP32-CAM läuft das `CameraWebServer`-Beispiel statt `kameraknoten.ino` |
| „Die Alarmanlage antwortet nicht“ beim Freischalten | wie oben – die Freigabe wird nur weitergegeben, wenn der Hauptknoten sich meldet |
| „Zu viele Fehlversuche“ beim Freischalten | 5 falsche Passwörter – eine Minute warten |
| Kein Livebild, Zustand und Technik gehen aber | ein anderer Browser oder Tab streamt schon – schließen oder in den Hintergrund legen; sonst wird Port 81 im Netz blockiert |
| Bild ruckelt | unter „Bild“ kleinere Auflösung oder höhere Zahl bei Qualität; Signalstärke unter „Technik“ prüfen |
| Bildstreifen oder Aussetzer | `XCLK_HZ` auf 16000000 senken |
| Push kommt nicht an | unter „Technik“ nachsehen: `Push ok`, aber nichts auf dem Handy → in der App genau das Thema aus `NTFY_THEMA` abonniert? Akku-Optimierung für ntfy ausschalten. `Push Fehler -…` (negativ) → `ntfy.sh` nicht erreichbar, Internet prüfen; `Push Fehler 429` → zu viele Meldungen, kurz warten; `Push aus` → `NTFY_THEMA` ist leer |
| Upload am ESP8266 startet nicht | Drähte von D3 und `RX` abziehen – D3 ist auch die FLASH-Taste, an `RX` hängt der Buzzer |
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
- Die PIN steht im Klartext im Sketch und damit im Flash. Wer den ESP in die
  Hand bekommt und auslesen kann, hat sie. Ein Hash hilft bei 4 Stellen
  nicht: Die 10.000 Möglichkeiten sind in Millisekunden durchgerechnet. Der
  eigentliche Schutz ist, dass der Hauptknoten innen sitzt – wer ihn
  ausbauen kann, ist schon drin. Verglichen wird die PIN laufzeitunabhängig,
  damit die Antwortzeit nicht verrät, wie viele Stellen schon stimmen.
- Am Tastenfeld gehen 5 Versuche pro Minute. Eine 4-stellige PIN ist so im
  Schnitt nach rund 17 Stunden erraten, falls jemand so lange ungestört
  probieren kann.
- WLAN-Passwort, Dashboard-Passwort und ntfy-Thema stehen in `secrets.h`.
  Die Datei ist nicht im Repository, im Flash des ESP32-CAM stehen die Werte
  aber weiter im Klartext.
- Das Kamerabild sieht jeder im WLAN, ohne Passwort, und die
  Kamera-Einstellungen (auch das Licht) kann jeder im WLAN ändern. Nur das
  Freischalten ist geschützt.
- Die Sabotageerkennung bemerkt einen Sensor, der kein Echo mehr liefert
  (abgedeckt, abgesteckt, weggedreht). Wird der ganze Hauptknoten stromlos
  gemacht, hilft sie nicht – dafür bräuchte es eine Notstromversorgung.
- Der Buzzer ist ein Signalgeber, keine Sirene. Zur Abschreckung braucht es
  100 dB+ über Relais oder MOSFET.
- Bei Stromausfall ist die Anlage aus.
- Ultraschall reagiert auf Temperatur. Bei starken Schwankungen im
  Außenbereich driftet die Grundlinie.
- Der Außenkasten ist nicht gegen Abreißen gesichert.
- Es wird nichts aufgezeichnet. Fotos gibt es nur in den Push-Meldungen, und
  die Kamera-Einstellungen gehen beim Neustart verloren.
- Push-Meldungen prüfen das Zertifikat des Servers nicht
  (`setInsecure()`). Verschlüsselt ist die Verbindung trotzdem, aber jemand,
  der sich gezielt dazwischenschaltet, könnte mitlesen. Für ein
  Funktionsmuster vertretbar, für eine echte Anlage nicht.
- Das ntfy-Thema steht im Klartext in `secrets.h` und damit auch im
  Flash des ESP32-CAM. Wer es kennt, liest mit und kann selbst Meldungen
  schicken. Fotos liegen bei `ntfy.sh` ein paar Stunden zum Abruf bereit.
- Das Livebild kann immer nur ein Browser gleichzeitig streamen.

---

## 11. Ausbaustufen

1. **Zugriff von unterwegs** über WireGuard oder Tailscale statt
   Portweiterleitung.
2. **Wachsende Sperre am Tastenfeld** – nach jeder weiteren Sperre doppelt
   so lange warten, dazu eine längere PIN. Das macht Durchprobieren
   aussichtslos.
3. **Erschütterungssensor** – die Sabotageerkennung für die Sensoren ist
   umgesetzt (`SABOTAGE_MS`). Als nächster Schritt ein GY-521 in den
   Außenkasten, damit auch Abreißen auffällt: Am Hauptknoten sind alle Pins belegt, aber
   am I2C-Bus ist Platz – der MPU-6050 hängt sich einfach mit dazu
   (Adresse 0x68).
4. **Richtige Sirene** über ein Relaismodul.
5. **Bilder speichern** bei Klingeln oder Alarm – der ESP32-CAM hat einen
   SD-Slot. Achtung: dann sind GPIO13, 14 und 15 belegt, die Link-Leitungen
   müssten umziehen.
6. **Türkontakt** mit der IR-Reflexlichtschranke, damit die Anlage weiß, ob
   die Tür überhaupt zu ist.
7. **Ereignisliste** im Dashboard – Klingel, Alarm, Freigaben mit Uhrzeit,
   dauerhaft im Flash des ESP32-CAM. Für die Uhrzeit ohne Internet käme die
   DS1307 zum Einsatz. Ebenso ließen sich die Kamera-Einstellungen im Flash
   speichern.
8. **Status-LED** innen: Am zweiten Expander sind P0 und P2 bis P7 noch frei. Eine
   LED mit Vorwiderstand gegen 3,3 V, die bei FREI leuchtet und bei ALARM
   blinkt – das 3D-Modell der Innenseite hat sie schon.
9. **Nachtmodus** – zu einer Uhrzeit das Piepen bei FREI und die Klingel am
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
| `kameraknoten/secrets.example.h` | Vorlage für `secrets.h` mit den Zugangsdaten (die echte `secrets.h` liegt nicht im Repo) |
| `anleitung.md` | Kurzfassung der Verkabelung |
| `steckanleitung.md` | Steckanleitung, Kabel für Kabel |
| `projektdokumentation.md` | dieses Dokument |

Außerhalb von `neu`:

| Datei / Ordner | Inhalt |
|---|---|
| `README.md` | Überblick fürs GitHub-Repo mit Diagrammen und 3D-Modellen |
| `abgabe/` | Projektdokumentation (.docx, .pdf), Präsentation (.pptx) und der Quellcode für die Abgabe, Zugangsdaten durch Platzhalter ersetzt |
| `docs/` | Renderings und STL-Modelle, dazu das Python-Skript, das sie erzeugt |
| `CameraWebServerScript/` | Espressif-Beispiel, nur für den Kameratest in Schritt 2 |

Die alte Variante mit zwei ESP8266 und ESP-NOW, das Archiv und die
Cirkit-Pläne sind gelöscht und stehen nur noch im Git-Verlauf. Die
ESP-NOW-Variante lohnt sich nur, falls Außenkasten und Türrahmen doch weiter
auseinanderliegen als etwa ein Meter – dann wird I2C unzuverlässig und eine
Zwei-Board-Lösung mit Funk ist der bessere Weg.
