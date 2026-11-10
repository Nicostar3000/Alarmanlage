<div align="center">

# 🚨 Alarmanlage – Durchgangsüberwachung für den Türrahmen

**Vier Ultraschallsensoren · PIN-Tastenfeld · Kamera · Klingel · Web-Dashboard**

![ESP8266](https://img.shields.io/badge/Hauptknoten-ESP8266-blue?logo=espressif&logoColor=white)
![ESP32-CAM](https://img.shields.io/badge/Kameraknoten-ESP32--CAM-red?logo=espressif&logoColor=white)
![Arduino](https://img.shields.io/badge/IDE-Arduino-00979D?logo=arduino&logoColor=white)
![Status](https://img.shields.io/badge/Status-Funktionsmuster-yellow)

<img src="docs/bilder/01_gesamt_aussen.png" alt="3D-Modell der Alarmanlage am Türrahmen, Ansicht von außen" width="55%">

*3D-Modell: Türrahmen mit vier Messlinien (rot) und dem Außenkasten mit Kamera, Klingel und Tastenfeld.*

</div>

---

## 📑 Inhalt

1. [Was die Anlage kann](#-was-die-anlage-kann)
2. [3D-Modelle](#-3d-modelle)
3. [Systemaufbau](#-systemaufbau)
4. [Ablauf und Zustände](#-ablauf-und-zustände)
5. [Verkabelung](#-verkabelung)
6. [Teileliste](#-teileliste)
7. [Inbetriebnahme](#-inbetriebnahme)
8. [Web-Dashboard](#-web-dashboard)
9. [Einstellungen](#-einstellungen)
10. [Grenzen](#-grenzen)
11. [Projektstruktur](#-projektstruktur)

---

## ✨ Was die Anlage kann

Vier Ultraschallsensoren messen quer durch die Türöffnung. Steht jemand in der
Messlinie, ohne dass die Anlage vorher freigeschaltet wurde, gibt es **Alarm**.

Freigeschaltet wird auf drei Wegen:

| 🔑 Weg | Wo | Wie |
|---|---|---|
| **Von außen** | Außenkasten | 4×4-Tastenfeld mit PIN |
| **Von innen** | Innenseite | Taster |
| **Aus der Ferne** | Browser | Web-Dashboard, nachdem jemand geklingelt hat |

Dazu kommen ein **Ding-Dong** beim Klingeln, ein **Live-Bild** im Browser und
**Push-Meldungen mit Foto** aufs Handy (App ntfy), wenn jemand
klingelt oder der Alarm losgeht.

> **Wichtigste Design-Entscheidung:** Die komplette Alarmlogik läuft auf dem
> Hauptknoten. Fällt WLAN, Router oder die Kamera aus, überwacht und
> alarmiert die Anlage unverändert weiter. Das Dashboard ist Komfort, keine
> Voraussetzung.

---

## 🧊 3D-Modelle

Alle Modelle liegen als **STL-Dateien** im Ordner [`docs/modelle`](docs/modelle).
GitHub zeigt STL-Dateien direkt im Browser als drehbares 3D-Modell an –
einfach auf den Dateilink klicken.

### Gesamtansicht

<table>
<tr>
<td align="center" width="50%">
<img src="docs/bilder/01_gesamt_aussen.png" alt="Außenseite"><br>
<b>Außenseite</b> – Kamera, Klingel, Tastenfeld
</td>
<td align="center" width="50%">
<img src="docs/bilder/02_gesamt_innen.png" alt="Innenseite"><br>
<b>Innenseite</b> – Hauptknoten mit Buzzer, Innentaster
</td>
</tr>
</table>

📦 Interaktiv: [`alarmanlage_gesamt.stl`](docs/modelle/alarmanlage_gesamt.stl) ·
[`messlinien.stl`](docs/modelle/messlinien.stl)

### Sensorhöhen

Alle vier Sensoren sitzen auf **einer** Seite des Rahmens und messen waagerecht
auf die gegenüberliegende Zarge. So werden Kinder, Erwachsene und jemand, der
sich duckt, erfasst.

<div align="center">
<img src="docs/bilder/04_front_sensorhoehen.png" alt="Frontansicht mit Sensorhöhen" width="45%">
</div>

| Sensor | Höhe | Erfasst |
|:---:|:---:|---|
| 4 | 150 cm | Oberkörper / Kopf |
| 3 | 110 cm | Rumpf |
| 2 | 70 cm | Hüfte / Kinder |
| 1 | 30 cm | Beine, geduckte Personen |

📦 Interaktiv: [`tuerrahmen_mit_sensoren.stl`](docs/modelle/tuerrahmen_mit_sensoren.stl)

### Außenkasten und Innenseite

<table>
<tr>
<td align="center" width="50%">
<img src="docs/bilder/05_aussenkasten.png" alt="Außenkasten" width="75%"><br>
<b>Außenkasten</b><br>ESP32-CAM-Linse · Klingelknopf · 4×4-Tastenfeld
</td>
<td align="center" width="50%">
<img src="docs/bilder/06_innenseite.png" alt="Innenseite" width="75%"><br>
<b>Innenseite</b><br>Hauptknoten · Buzzer · Status-LED · Innentaster
</td>
</tr>
</table>

📦 Interaktiv: [`aussenkasten.stl`](docs/modelle/aussenkasten.stl) ·
[`innenseite.stl`](docs/modelle/innenseite.stl)

### Bauteile

<table>
<tr>
<td align="center" width="33%">
<img src="docs/bilder/07_hcsr04.png" alt="HC-SR04" width="85%"><br>
<b>HC-SR04</b> (×4)<br>
<a href="docs/modelle/sensor_hcsr04.stl">STL</a>
</td>
<td align="center" width="33%">
<img src="docs/bilder/09_esp32cam.png" alt="ESP32-CAM" width="70%"><br>
<b>ESP32-CAM</b><br>
<a href="docs/modelle/esp32cam_modul.stl">STL</a>
</td>
<td align="center" width="33%">
<img src="docs/bilder/08_breadboard.png" alt="Breadboard" width="100%"><br>
<b>Breadboard-Aufbau</b> Hauptknoten<br>
<a href="docs/modelle/breadboard_hauptknoten.stl">STL</a>
</td>
</tr>
</table>

> Die Modelle sind vereinfachte Darstellungen zur Veranschaulichung (Maße in
> Millimetern, grob maßstäblich). Sie werden mit
> [`docs/modelle_erzeugen.py`](docs/modelle_erzeugen.py) erzeugt
> (`python docs/modelle_erzeugen.py docs`, benötigt `numpy`, `matplotlib`,
> `pillow`).

---

## 🏗️ Systemaufbau

Zwei Knoten mit klarer Rollenverteilung, verbunden über **zwei Drähte
seriell** – kein Funk, kein Broker, kein Raspberry Pi.

```mermaid
flowchart LR
    subgraph HK["🧠 Hauptknoten · ESP8266 (NodeMCU)"]
        direction TB
        LOGIK["Alarmlogik<br/>Zustandsmaschine"]
        S["4× HC-SR04<br/>Ultraschall"]
        PCF["2× PCF8574<br/>I²C-Expander"]
        KP["4×4 Tastenfeld"]
        TI["Innentaster"]
        BZ["🔔 Buzzer"]
        S --> LOGIK
        PCF --> LOGIK
        KP --> PCF
        TI --> PCF
        LOGIK --> BZ
    end

    subgraph KK["📷 Kameraknoten · ESP32-CAM"]
        direction TB
        CAM["Kamera"]
        KL["Klingelknopf"]
        WEB["Webserver<br/>Dashboard"]
        CAM --> WEB
        KL --> WEB
    end

    HK <-->|"Serielle Verbindung<br/>TX / RX / GND"| KK
    WEB <-->|WLAN| BROWSER["💻 Browser"]
    WEB -->|Internet| PUSH["📱 Push<br/>ntfy"]
```

| Knoten | Aufgabe |
|---|---|
| **Hauptknoten** (ESP8266) | Sensoren, Tastenfeld, Buzzer, Innentaster – die komplette Alarmlogik |
| **Kameraknoten** (ESP32-CAM) | Kamera, Klingelknopf, Webdashboard, Push-Meldungen |

**Warum zwei Boards?** Der ESP8266 kann keine Kamera (zu wenig RAM, keine
Schnittstelle). Das 4×4-Tastenfeld würde 8 GPIOs belegen – mit den
PCF8574-Expandern hängt es stattdessen am I²C-Bus und braucht nur 2 Leitungen.

---

## 🔄 Ablauf und Zustände

```mermaid
stateDiagram-v2
    [*] --> SCHARF: Start + Grundlinie messen

    SCHARF --> ALARM: Sensor löst aus<br/>oder 3 s kein Echo
    ALARM --> SCHARF: nach 15 s<br/>oder Freigabe (= Alarm aus)

    SCHARF --> FREI: richtige PIN<br/>Innentaster<br/>Dashboard-Freigabe

    FREI --> FREI: erneute Freigabe<br/>(Zeit beginnt von vorn)
    FREI --> SCHARF: ≥ 5 s und Durchgang 2 s frei<br/>oder spätestens nach 20 s

    note right of SCHARF
        5× falsche PIN sperrt nur das
        Tastenfeld für 60 s. Innentaster
        und Dashboard funktionieren weiter.
    end note
```

| Situation | Was passiert |
|---|---|
| Anlage scharf, jemand geht durch | 🔊 Alarm-Piepen, 15 s lang |
| Richtige PIN | ✅ Bestätigungston, Anlage geht auf **FREI** |
| Freigabe während ALARM | nur **Alarm aus**, Anlage bleibt scharf – die nächste Freigabe gibt frei |
| Zustand FREI | leises Ticken, einmal pro Sekunde |
| Erste 5 s nach Freigabe | kein Alarm, egal was die Sensoren sehen |
| Nach 5 s | schärft, sobald der Durchgang 2 s am Stück frei ist |
| Nach 20 s | schärft **auf jeden Fall** |
| 5× falsche PIN | Tastenfeld 60 s gesperrt |
| 5× falsches Dashboard-Passwort | Freischalten im Dashboard 60 s gesperrt |
| Sensor 3 s ohne Echo (abgedeckt, Kabel ab) | 🔊 Alarm, einmal pro Störung |
| Klingelknopf | 🔔 Ding-Dong, Meldung im Dashboard, Push mit Foto |
| Alarm | zusätzlich Push mit Foto |

### So misst die Anlage

- Alle vier Sensoren teilen sich **einen** Trigger-Pin. Alle 60 ms werden sie gemeinsam ausgelöst, und alle vier Echos werden **gleichzeitig** ausgemessen.
- Beim Start wird eine **Grundlinie** (leere Türöffnung) gemessen – Durchgang dabei freihalten. Ein Sensor, der dabei kein Echo liefert, wird nicht überwacht; das steht im Monitor.
- Alarm gibt es erst, wenn ein Sensor **zweimal hintereinander** einen um mehr als 15 cm kürzeren Abstand misst. Einzelne Ausreißer lösen nichts aus. Dafür reicht gut 0,1 s in der Messlinie – auch zügiges Durchgehen wird erkannt.
- Liefert ein Sensor im Zustand SCHARF **3 s lang kein Echo**, gibt es ebenfalls Alarm. So fällt auf, wenn jemand einen Sensor zuhält oder absteckt.

---

## 🔌 Verkabelung

<div align="center">
<img src="Alarmanlage%20Schaltplan.png" alt="Schaltplan" width="85%"><br>
<i>Schaltplan (Cirkit Designer)</i>
</div>

### Pinbelegung Hauptknoten (NodeMCU)

| NodeMCU | GPIO | Verbunden mit |
|:---:|:---:|---|
| `D1` | 5 | I²C **SDA** → beide PCF8574 |
| `D2` | 4 | I²C **SCL** → beide PCF8574 |
| `D8` | 15 | **TRIG** aller 4 HC-SR04 |
| `D5` | 14 | ECHO Sensor 1 (über Spannungsteiler) |
| `D6` | 12 | ECHO Sensor 2 (über Spannungsteiler) |
| `D7` | 13 | ECHO Sensor 3 (über Spannungsteiler) |
| `D0` | 16 | ECHO Sensor 4 (über Spannungsteiler) |
| `RX` | 3 | Buzzer `S` |
| `D4` | 2 | TX → ESP32-CAM GPIO13 |
| `D3` | 0 | RX ← ESP32-CAM GPIO14 |
| `3V3` | – | PCF8574 ×2, Buzzer `+` |
| `VIN` | – | VCC der HC-SR04 (5 V) |

### I²C-Expander

| Expander | Adresse | Aufgabe |
|:---:|:---:|---|
| #1 | `0x20` | 4×4-Tastenfeld (P0–P3 Zeilen, P4–P7 Spalten) |
| #2 | `0x21` | Innentaster an P1 (P0 frei lassen – Prüfbit) |

> Je nach Modul-Bauform sind es `0x27` / `0x26`. Maßgeblich ist die Ausgabe
> beim Start unter „Gefundene I2C-Geräte".

### Spannungsteiler für die Echo-Leitungen (×4)

Die HC-SR04 geben auf Echo **5 V** aus, der ESP8266 verträgt nur **3,3 V**.

```
HC-SR04 ECHO ──[ 1 kΩ ]──┬── NodeMCU (D5 / D6 / D7 / D0)
                         │
                      [ 2 kΩ ]
                         │
                        GND
```

### Kameraknoten (ESP32-CAM)

| ESP32-CAM | Verbunden mit |
|:---:|---|
| `GPIO15` | Klingelknopf (gegen GND) |
| `GPIO13` (RX) | ← NodeMCU `D4` |
| `GPIO14` (TX) | → NodeMCU `D3` |
| `GND` (**der neben 5V**) | gemeinsame Masse |
| `5V` | 5 V von der `5V`-Buchse des USB-Adapters |

Zum Hochladen sitzt die Kamera auf ihrem USB-Adapter (ESP32-CAM-MB), im
Betrieb ist sie einzeln verkabelt. Den Strom liefert weiter der Adapter: seine
Buchsen `5V` und `GND` per Kabel an `5V` der Kamera bzw. an die GND-Schiene.

> ⚠️ **Wichtig**
> - **Alle GND miteinander verbinden**, auch die der beiden Boards.
> - **PCF8574 an 3,3 V, nicht an 5 V!** Sonst liegen 5 V auf dem I²C-Bus und der ESP stirbt.
> - Vor jedem Upload auf den ESP8266 das Buzzer-Kabel von `RX` abziehen.
> - An der ESP32-CAM **nur den GND neben 5V** benutzen. Der GND zwischen `IO0` und `VCC` ist bei manchen Boards kein Masse-Pin – dann startet die Kamera nicht. `IO12` frei lassen.
> - `D3` und `D4` sind Boot-Pins und müssen beim Start HIGH sein. Ein stromloser ESP32-CAM kann sie nach unten ziehen – beide Boards aus derselben Quelle versorgen.
> - Vor jeder Änderung an der Verkabelung **USB abziehen**.

Die komplette Kabel-für-Kabel-Anleitung steht in
[`neu/steckanleitung.md`](neu/steckanleitung.md).

---

## 🧰 Teileliste

| Teil | Anzahl | Zweck |
|---|:---:|---|
| ESP8266MOD (NodeMCU) | 1 | Hauptknoten |
| ESP32-CAM (AI-Thinker) mit USB-Adapter (ESP32-CAM-MB) | 1 | Kameraknoten |
| PCF8574-Portexpander | 2 | Tastenfeld und Innentaster |
| HC-SR04 Ultraschallsensor | 4 | Durchgangserkennung |
| 4×4-Matrix-Tastenfeld | 1 | PIN-Eingabe |
| Buzzer 3-Pin (KY-012, aktiv) | 1 | Signal- und Alarmton |
| Taster 4-polig | 2 | Innentaster, Klingelknopf |
| Widerstand 1 kΩ / 2 kΩ | je 4 | Spannungsteiler Echo |
| Breadboard | 1–2 | Aufbau |
| Jumperkabel M-M und M-W | 53 | Verkabelung |
| USB-Kabel (mit Datenleitungen) | 2 | Strom und Programmierung |

---

## 🚀 Inbetriebnahme

1. **Boardpakete** für ESP8266 und ESP32 in der Arduino IDE installieren.
2. **Bibliotheken**: `Keypad` (Stanley/Brevig) und `Keypad_I2C` (Joe Young).
3. Hardware **schrittweise** aufbauen und nach jedem Abschnitt testen:
   I²C → Tastenfeld → Sensoren → Kameraknoten. Den I²C-Bus prüft der
   Hauptknoten-Sketch beim Start selbst („Gefundene I2C-Geräte“). Ein
   fertiger I²C-Scanner findet hier nichts, weil er SDA und SCL andersherum
   erwartet.
4. Sketches flashen:

| Knoten | Sketch | Board in der IDE |
|---|---|---|
| Hauptknoten | [`neu/alarmanlage_hauptknoten`](neu/alarmanlage_hauptknoten/alarmanlage_hauptknoten.ino) | NodeMCU 1.0 (ESP-12E) |
| Kameraknoten | [`neu/kameraknoten`](neu/kameraknoten/kameraknoten.ino) | AI Thinker ESP32-CAM, Partition **Huge APP (3MB No OTA/1MB SPIFFS)** |

5. Im Kameraknoten in **`zugangsdaten.h`** `WLAN_SSID`, `WLAN_PASSWORT`, `DASHBOARD_PW` (lang, nicht `geheim`) und für Push `NTFY_THEMA` prüfen. `FESTE_IP` steht in `kameraknoten.ino`. `stream.cpp` und `zugangsdaten.h` müssen im selben Ordner wie `kameraknoten.ino` liegen.
6. **Wichtigster Test:** USB vom ESP32-CAM abziehen – die Anlage muss unverändert weiterlaufen.
7. Zügig durch die Tür gehen → Alarm. Einen Sensor mit einem Tuch abdecken → nach etwa 3 s Alarm.

Details, Fehlersuche und Stromversorgung: [`neu/projektdokumentation.md`](neu/projektdokumentation.md).

---

## 🌐 Web-Dashboard

Erreichbar unter der IP, die der Kameraknoten beim Start ausgibt, oder unter
**`http://alarmanlage.local`**.

| Bereich | Was er zeigt |
|---|---|
| **Kamerabild** | aus, bis es **klingelt oder Alarm** ist – dann geht es von selbst an und danach wieder aus; „Jetzt ansehen“ schaltet es von Hand an. Umschalter **Live** (MJPEG-Stream von Port 81) / **Einzelbilder**, der Browser merkt sich die Wahl |
| **Kamera** | Auflösung, Kompression, Helligkeit, Kontrast, Sättigung, Belichtung, Lichtsituation, **Licht** über die Blitz-LED, 180°-Drehung; **Foto speichern** und **Standardwerte**. Alles bleibt nach einem Neustart erhalten |
| **Zustand** | Scharf, Freigegeben, ALARM – oder **„Keine Verbindung zur Anlage“**, wenn der Hauptknoten 6 s schweigt |
| **Freischalten** | mit Passwort; während eines Alarms heißt der Knopf **„Alarm ausschalten“** |
| **Ereignisse** | die letzten 10 mit Uhrzeit: Klingel, Alarm, Freigaben, falsche Passwörter, Verbindung, Neustart nach Absturz oder Unterspannung |
| **Anlage einstellen** | mit Passwort: Freigabe-Mindest- und -Höchstdauer, Alarmdauer, **PIN am Tastenfeld** ändern |
| **Technik** | Laufzeit, Bilder/s, freier RAM und PSRAM, WLAN-Stärke, Ergebnis der letzten Push-Meldung |

PIN und Zeiten speichert der Hauptknoten im Flash; die Werte im Sketch sind
nur Startwerte. **PIN vergessen?** Innentaster gedrückt halten und den
Hauptknoten einschalten – dann gelten wieder die Startwerte.

- **Flüssigeres Bild:** kleinere Auflösung oder mehr Kompression. 640 × 480 ist der Standard, 320 × 240 (die kleinste) läuft sehr flüssig. Der Stream ist auf 20 Bilder/s begrenzt. Ruckelt „Live“ trotzdem, auf **Einzelbilder** umschalten – bei schwachem WLAN oft flüssiger.
- **Livebild:** Das `<img>`-Element zeigt den MJPEG-Stream direkt an, der Browser dekodiert selbst. Oben links steht, wie viele Bilder pro Sekunde ankommen (`Live · 8.5 B/s`). Die WLAN-Sendeleistung steht auf vollen 19,5 dBm – mit 13 dBm ruckelte das Bild oder lud gar nicht.
- **Stream hängt?** Jeder Stream trägt eine Kennung; der Kameraknoten meldet unter `/status`, wie alt das letzte Bild ist. Kommt 8 s keins, verbindet sich die Seite neu. Liegt der Tab im Hintergrund, endet der Stream. Liefert die Kamera selbst keine Bilder mehr, startet der Kameraknoten neu.
- **WLAN:** Oben rechts im Bild steht die Signalstärke. Reißt die Verbindung ab, steht der Grund unter „Ereignisse“ (z. B. `WLAN weg: Signal verloren (200)`), und der Kameraknoten verbindet sich selbst neu. Beim Handy-Hotspot 2,4 GHz einstellen – Details in der [Projektdokumentation](neu/projektdokumentation.md#wlan-und-handy-hotspot).
- **Nach einem Absturz** startet die Kamera mit Standardwerten (640 × 480, Licht aus); unter „Ereignisse“ steht dann z. B. `Neustart (Unterspannung), Kamera auf Standard` oder `Neustart (Kamera hing), …`. Ist das WLAN 5 min am Stück weg, startet der Kameraknoten neu (`Neustart (WLAN weg)`).
- **Licht:** Die Blitz-LED geht im Dashboard bis 60 % – mehr kann zusammen mit dem WLAN-Sender die Spannung einbrechen lassen (`LICHT_MAX_PROZENT`).
- Streamen kann nur **ein** Browser gleichzeitig; ein zweiter bekommt nach etwa 8 s automatisch Einzelbilder und wechselt zurück auf „Live“, sobald der Stream frei ist. Steht dauernd „Einzelbilder“, hat oft ein anderes Gerät oder ein zweiter Tab das Dashboard offen.
- Das Passwort geht per POST und landet nicht in Adresszeile oder Verlauf. Nach **5 falschen Passwörtern** ist das Freischalten 60 s gesperrt – wie am Tastenfeld.

| Adresse | Zweck |
|---|---|
| `/` | Bedienseite |
| `:81/stream` | Live-Bild (MJPEG) |
| `/capture` | einzelnes JPEG |
| `/status` | Zustand, Verbindung, Klingel, Ereignisse und Technik-Werte als JSON |
| `/freigeben` | Freigabe bzw. Alarm aus (POST, Feld `pw`) |
| `/kamera` | Kamera-Einstellungen lesen (GET) oder ändern (POST) |
| `/einstellungen` | geltende Zeiten und ob ntfy eingerichtet ist (GET) |
| `/zeiten`, `/pin` | Zeiten ändern, PIN ändern (POST, mit `pw`) |

### 📱 Push-Meldungen

Bei Klingel und Alarm schickt der Kameraknoten über **ntfy** (`ntfy.sh`) eine
Meldung **mit Foto**, außerdem eine Warnung, wenn der Hauptknoten nicht mehr
antwortet. Antippen der Meldung öffnet das Dashboard (geht im eigenen WLAN).
Kein Konto und kein Token nötig.

| Schritt | Was |
|---|---|
| 1 | App **ntfy** aufs Handy laden (Android/iPhone, kostenlos) |
| 2 | In der App **+** tippen und das Thema aus `NTFY_THEMA` in `zugangsdaten.h` abonnieren – mehrere Personen abonnieren dasselbe Thema |
| 3 | Eigenes Thema? Langen, zufälligen Namen bei `NTFY_THEMA` eintragen – **wer den Namen kennt, liest mit** |

Zum Prüfen einmal klingeln. Schlägt eine Meldung fehl, steht das mit
Fehlercode unter „Ereignisse“.

E-Mail ist absichtlich nicht dabei: braucht ein Mailkonto mit App-Passwort,
kommt oft verzögert an. Schritt für Schritt steht alles in der
[Projektdokumentation, Abschnitt 7](neu/projektdokumentation.md#7-dashboard-und-push-meldungen).

> ⚠️ Die echten Zugangsdaten (WLAN, ntfy-Thema) stehen in `zugangsdaten.h`
> und liegen mit im Repo – das geht nur, solange es **privat** bleibt. Vor
> einem Veröffentlichen die Datei entfernen und die Passwörter ändern.

---

## ⚙️ Einstellungen

Die wichtigsten Werte im Sketch des Hauptknotens. Die ersten vier sind
Startwerte und lassen sich im Dashboard ändern:

| Einstellung | Standard | Bedeutung |
|---|:---:|---|
| `PIN_START` | `1234` | Start-PIN |
| `FREIGABE_S` | 5 s | Start-Mindestdauer der Freigabe |
| `FREIGABE_MAX_S` | 20 s | Start-Höchstdauer der Freigabe |
| `ALARM_S` | 15 s | Start-Alarmdauer |
| `SCHWELLE_CM` | 15 | wie stark der Abstand fallen muss |
| `TREFFER_NOETIG` | 2 | Messungen in Folge bis zum Alarm |
| `FREI_RUHE_MS` | 2 s | Durchgang so lange frei, bis wieder scharf |
| `STOERUNG_MS` | 3 s | so lange ohne Echo, bis es Alarm gibt |
| `MAX_FEHLVERSUCHE` | 5 | Fehlversuche bis zur Sperre |
| `SPERRE_MS` | 60 s | Sperrdauer |
| `KLINGEL_DING_HZ` / `KLINGEL_DONG_HZ` | 659 / 523 Hz | Tonhöhen des Ding-Dong; 0 = ohne Tonhöhe |
| `FREI_TICK_MS` / `FREI_TICK_PAUSE_MS` | 30 ms / 1 s | Freizeichen; `FREI_TICK_MS = 0` = aus |
| `BUZZER_LEISE_PWM` | 80 | Lautstärke des Ticks (1–1023) |
| `PASSIV_HZ` | 0 | bei passivem Buzzer die Tonhöhe, z. B. 2000 |

Kameraknoten, in `zugangsdaten.h`:

| Einstellung | Standard | Bedeutung |
|---|:---:|---|
| `WLAN_SSID` / `WLAN_PASSWORT` | – | Zugangsdaten |
| `DASHBOARD_PW` | `geheim` | Passwort fürs Freischalten – unbedingt ändern |
| `NTFY_THEMA` | leer = aus | Push über ntfy – Thema in der App abonnieren |

Kameraknoten, in `kameraknoten.ino`:

| Einstellung | Standard | Bedeutung |
|---|:---:|---|
| `PW_MAX_FEHLVERSUCHE` | 5 | falsche Passwörter bis zur Sperre |
| `PW_SPERRE_MS` | 60 s | Sperrdauer im Dashboard |
| `FESTE_IP` | `192.168.178.250` | feste Adresse fürs Dashboard; passt sie nicht oder ist sie belegt, bleibt es bei der automatischen |
| `WLAN_SENDELEISTUNG` | 19,5 dBm | volle Leistung wie ab Werk – das Livebild braucht sie. Weniger = kleinere Stromspitzen, aber weniger Reichweite und ruckeliges Bild. Bei `Neustart (Unterspannung)` zuerst die Stromversorgung verbessern |
| `PUSH_KLINGEL_PAUSE_MS` | 15 s | höchstens eine Klingel-Meldung pro … |
| `XCLK_HZ` | 20 MHz | Kameratakt; bei Bildstreifen 16 MHz |
| `LICHT_MAX_PROZENT` | 60 % | höchste Helligkeit der Blitz-LED |
| `WLAN_NEUSTART_MS` | 5 min | so lange ganz ohne WLAN, dann Neustart |

---

## ⚠️ Grenzen

Das ist ein **Funktionsmuster**, keine zertifizierte Sicherheitsanlage.

- Das Dashboard läuft über **HTTP**. **Nicht per Portweiterleitung ins Internet freigeben** – für Zugriff von unterwegs WireGuard oder Tailscale nutzen.
- Start-PIN und Dashboard-Passwort stehen im Klartext im Code bzw. in `zugangsdaten.h`.
- Das Kamerabild sieht jeder im WLAN ohne Passwort, und die Kamera-Einstellungen kann jeder im WLAN ändern; geschützt sind Freischalten, PIN und Zeiten.
- Der Buzzer ist ein Signalgeber, keine Sirene.
- Bei Stromausfall ist die Anlage aus.
- Ultraschall reagiert auf Temperatur; die Grundlinie kann driften.
- Nichts wird dauerhaft gespeichert: Die Ereignisliste hält die letzten 10 bis zum Neustart, Fotos gibt es nur in den Push-Meldungen.
- Push-Meldungen prüfen das Server-Zertifikat nicht (`setInsecure()`) – verschlüsselt, aber nicht gegen gezieltes Dazwischenschalten geschützt.

Ideen für Ausbaustufen (Sabotageschutz, Sirene per Relais, Status-LED,
Nachtmodus, Gäste-PIN, Bilder auf SD, Türkontakt) stehen in der
[Projektdokumentation](neu/projektdokumentation.md#11-ausbaustufen).

---

## 📁 Projektstruktur

```
Alarmanlage/
├── README.md                    ← diese Datei
├── Alarmanlage Schaltplan.png   Schaltplan
├── docs/
│   ├── bilder/                  Renderings der 3D-Modelle
│   ├── modelle/                 STL-Dateien (in GitHub drehbar)
│   └── modelle_erzeugen.py      Generator für Modelle und Bilder
├── neu/                         ✅ aktueller Stand
│   ├── alarmanlage_hauptknoten/ Sketch ESP8266
│   ├── kameraknoten/            Sketch ESP32-CAM (mit stream.cpp und zugangsdaten.h)
│   ├── anleitung.md             Kurzfassung Verkabelung
│   ├── steckanleitung.md        Kabel für Kabel
│   └── projektdokumentation.md  ausführliche Doku
└── CameraWebServerScript/       Espressif-Beispiel, nur zum Kameratest
```

Ältere Stände (ESP-NOW-Variante, Archiv) stehen nur noch im Git-Verlauf.
 
---

<div align="center">

Ausbildung · Lernfeld 7 · Projekt Alarmanlage

</div>
