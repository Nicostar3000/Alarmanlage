<div align="center">

# 🚨 Alarmanlage – Durchgangsüberwachung für den Türrahmen

**Vier Ultraschallsensoren · PIN-Tastenfeld · Kamera · Klingel · Web-Dashboard**

Nico Arndt · Mats Packruhn · Klasse AIFS51 · Lernfeld 7 – Cyber-Physische Systeme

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

Dazu kommen ein **Klingelton** am Buzzer, ein **Live-Bild** im Browser mit
einstellbarer Kamera und Blitz-LED sowie **Push-Meldungen mit Foto** aufs Handy
(App **ntfy**), wenn jemand klingelt oder der Alarm losgeht.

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
        WEB["2 Webserver<br/>Dashboard + Livebild"]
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

    SCHARF --> ALARM: Sensor löst aus
    ALARM --> FREI: richtige PIN<br/>Innentaster<br/>Dashboard-Freigabe

    SCHARF --> FREI: richtige PIN<br/>Innentaster<br/>Dashboard-Freigabe

    FREI --> SCHARF: Durchgang benutzt und 2 s frei<br/>oder 20 s ungenutzt

    note right of SCHARF
        5× falsche PIN sperrt nur das
        Tastenfeld für 60 s. Innentaster
        und Dashboard funktionieren weiter.
    end note
```

| Situation | Was passiert |
|---|---|
| Anlage scharf, jemand geht durch | 🔊 Alarm, schnelles Piepen, bis jemand freigibt |
| Richtige PIN | ✅ Bestätigungston, Anlage geht auf **FREI** |
| Freigabe während ALARM | Alarm aus, die Anlage geht direkt auf **FREI** |
| Zustand FREI | langsames Piepen – erinnert daran, dass gerade nicht überwacht wird |
| Jemand geht durch | sobald der Durchgang danach 2 s frei ist, wieder **SCHARF** |
| Niemand geht durch | nach 20 s wieder **SCHARF** |
| 5× falsche PIN | Tastenfeld 60 s gesperrt |
| 5× falsches Dashboard-Passwort | Freischalten im Dashboard 60 s gesperrt |
| Klingelknopf | 🔔 dreifacher Ton am Buzzer, Hinweis im Dashboard, Push mit Foto |
| Alarm | zusätzlich Push mit Foto |
| Hauptknoten antwortet nicht mehr | Dashboard zeigt „Anlage nicht verbunden“, Push-Warnung |

### So misst die Anlage

- Alle vier Sensoren teilen sich **einen** Trigger-Pin. Gemessen wird **reihum**: alle 50 ms ein Sensor, jeder einzelne also alle 200 ms. So stört kein Sensor das Echo eines anderen.
- Beim Start wird eine **Grundlinie** (leere Türöffnung) gemessen – Durchgang dabei freihalten. Erkannt wird später nicht ein fester Abstand, sondern die Abweichung von der Grundlinie.
- **Plausibilisierung:** Ein Sensor wechselt erst dann auf „belegt“ (oder zurück), wenn **zwei Messungen hintereinander** übereinstimmen. Ein einzelnes Streuecho löst nichts aus; Alarm kommt spätestens 0,4 s nach dem Betreten der Messlinie.
- Auf ein Echo wird höchstens 12 ms gewartet – das reicht für 2 m und hält den Programmablauf flüssig.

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
| `D4` | 2 | TX → ESP32-CAM GPIO13 |
| `D3` | 0 | RX ← ESP32-CAM GPIO14 |
| `RX` | 3 | Buzzer `S` (HIGH = Ton an) |
| `3V3` | – | PCF8574 ×2, Buzzer `+` |
| `VIN` | – | VCC der HC-SR04 (5 V) |

### I²C-Expander

| Expander | Adresse | Aufgabe |
|:---:|:---:|---|
| #1 | `0x20` | 4×4-Tastenfeld (P0–P3 Zeilen, P4–P7 Spalten) |
| #2 | `0x21` | Innentaster an P1 (P0 und P2–P7 frei) |

Der Buzzer hängt nicht am Expander, sondern direkt am NodeMCU: `S` an `RX`,
`+` an `3V3`, `−` an GND. Der Sketch öffnet den seriellen Monitor nur zum
Senden (`SERIAL_TX_ONLY`), deshalb ist `RX` frei.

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
> - An der ESP32-CAM **nur den GND neben 5V** benutzen. Der GND zwischen `IO0` und `VCC` ist bei manchen Boards kein Masse-Pin – dann startet die Kamera nicht. `IO12` frei lassen.
> - `D3` und `D4` sind Boot-Pins und müssen beim Start HIGH sein. Ein stromloser ESP32-CAM kann sie nach unten ziehen – beide Boards aus derselben Quelle versorgen.
> - Vor jedem Upload auf den NodeMCU die Drähte an `RX` (Buzzer) und `D3` abziehen – beide Pins braucht der Programmer.
> - Vor jeder Änderung an der Verkabelung **USB abziehen**.

Die komplette Kabel-für-Kabel-Anleitung steht in
[`neu/steckanleitung.md`](neu/steckanleitung.md).

---

## 🧰 Teileliste

| Teil | Anzahl | Zweck |
|---|:---:|---|
| ESP8266MOD (NodeMCU) | 1 | Hauptknoten |
| ESP32-CAM (AI-Thinker) mit USB-Adapter (ESP32-CAM-MB) | 1 | Kameraknoten |
| PCF8574-Portexpander | 2 | Tastenfeld; Innentaster |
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
| Kameraknoten | [`neu/kameraknoten`](neu/kameraknoten/kameraknoten.ino) | AI Thinker ESP32-CAM, Partition **Huge APP (3MB No OTA/1MB SPIFFS)**, PSRAM **Enabled** |

5. Im Kameraknoten oben im **Konfigurationsblock** `WLAN_SSID`, `WLAN_PASSWORT`, `DASHBOARD_PW` (lang, nicht `geheim`) und für Push `NTFY_THEMA` prüfen. Der Kameraknoten ist eine einzige Datei – keine weiteren Dateien im Ordner.
6. **Wichtigster Test:** USB vom ESP32-CAM abziehen – die Anlage muss unverändert weiterlaufen.
7. Zügig durch die Tür gehen → Alarm. `1234#` am Tastenfeld → FREI, durchgehen → 2 s danach wieder SCHARF.

Details, Fehlersuche und Stromversorgung: [`neu/projektdokumentation.md`](neu/projektdokumentation.md).

---

## 🌐 Web-Dashboard

Erreichbar unter der IP, die der Kameraknoten beim Start ausgibt, oder unter
**`http://alarmanlage.local`**.

| Bereich | Was er zeigt |
|---|---|
| **Zustand** | Scharf, Freigegeben, ALARM – oder **„Anlage nicht verbunden“**, wenn der Hauptknoten 8 s schweigt, und „Kamera nicht erreichbar“, wenn das Dashboard selbst nicht antwortet |
| **Kamerabild** | Livebild (MJPEG-Stream von Port 81), solange die Seite offen und sichtbar ist; oben rechts die Bilder pro Sekunde |
| **Tür freischalten** | mit Passwort; darüber der Hinweis **„Es hat geklingelt“** (60 s lang) |
| **Bild** | Auflösung (bis 1600 × 1200 mit PSRAM), Qualität, **Schnappschuss speichern**, **Standardwerte** |
| **Einstellungen** | Helligkeit, Kontrast, Sättigung, Effekte, Weißabgleich, Belichtung, Verstärkung, Pixelkorrektur, Spiegeln, Auf den Kopf, Testbild, **Licht** (Blitz-LED) |
| **Technik** | Auflösung, Bilder/s, freier RAM und PSRAM, WLAN-Stärke, Ergebnis der letzten Push-Meldung |

PIN und Zeiten stehen fest im Sketch des Hauptknotens, im Dashboard lassen
sie sich nicht ändern. Die Kamera-Einstellungen gelten sofort, aber nur bis zum
nächsten Neustart – danach startet die Kamera wieder mit 800 × 600 und
Qualität 12.

- **Flüssigeres Bild:** kleinere Auflösung oder eine höhere Zahl bei „Qualität“ (= stärkere Kompression). Je höher die Auflösung, desto weniger Bilder pro Sekunde – oben rechts im Bild steht, was gerade ankommt.
- **Stream reißt ab?** Die Seite verbindet sich nach 2,5 s selbst neu. Ist der Tab verdeckt, endet der Stream und startet wieder, sobald man hinschaut. Liefert die Kamera dauerhaft keine Bilder mehr, startet der Kameraknoten neu.
- **WLAN:** Der Kameraknoten verbindet sich selbst neu. Ist das WLAN 45 s lang weg, startet er neu. Nur 2,4-GHz-Netze, beim Handy-Hotspot also 2,4 GHz einstellen.
- Streamen kann nur **ein** Browser gleichzeitig – der Stream-Server hat einen einzigen Task. Ein zweiter wartet, bis der erste die Seite schließt oder in den Hintergrund legt.
- Nach **5 falschen Passwörtern** ist das Freischalten 60 s gesperrt – wie am Tastenfeld.

| Adresse | Zweck |
|---|---|
| `/` | Bedienseite |
| `:81/stream` | Livebild (MJPEG) |
| `/capture` | einzelnes JPEG (Schnappschuss) |
| `/status` | Zustand, Verbindung, Klingel, Technik und Push als JSON |
| `/einstellungen` | alle Kamerawerte und die möglichen Auflösungen als JSON |
| `/control?var=…&val=…` | eine Kamera-Einstellung setzen |
| `/standard` | Kamera auf Standardwerte |
| `/freigeben?pw=…` | Tür freischalten |

### 📱 Push-Meldungen

Bei Klingel und Alarm schickt der Kameraknoten über **ntfy** (`ntfy.sh`) eine
Meldung **mit Foto**, außerdem eine Warnung, wenn der Hauptknoten nicht mehr
antwortet. Antippen der Meldung öffnet das Dashboard (geht im eigenen WLAN).
Kein Konto und kein Token nötig.

| Schritt | Was |
|---|---|
| 1 | App **ntfy** aufs Handy laden (Android/iPhone, kostenlos) |
| 2 | In der App **+** tippen und das Thema aus `NTFY_THEMA` (oben in `kameraknoten.ino`) abonnieren – mehrere Personen abonnieren dasselbe Thema |
| 3 | Eigenes Thema? Langen, zufälligen Namen bei `NTFY_THEMA` eintragen – **wer den Namen kennt, liest mit** |

Zum Prüfen einmal klingeln. Wie die letzte Meldung ausgegangen ist, steht im
Dashboard unter „Technik“ (`Push ok`, `Push Fehler …`) und im seriellen
Monitor. Höchstens eine Klingel-Meldung alle 15 s.

E-Mail ist absichtlich nicht dabei: braucht ein Mailkonto mit App-Passwort,
kommt oft verzögert an. Schritt für Schritt steht alles in der
[Projektdokumentation, Abschnitt 7](neu/projektdokumentation.md#7-dashboard-und-push-meldungen).

> ⚠️ Die echten Zugangsdaten (WLAN, Dashboard-Passwort, ntfy-Thema) stehen im
> Konfigurationsblock von `kameraknoten.ino` und liegen mit im Repo – das geht
> nur, solange es **privat** bleibt. Vor einem Veröffentlichen durch
> Platzhalter ersetzen und die Passwörter ändern.

---

## ⚙️ Einstellungen

Hauptknoten, oben im Sketch (Konfigurationsblock):

| Einstellung | Standard | Bedeutung |
|---|:---:|---|
| `PIN_CODE` | `1234` | PIN am Tastenfeld |
| `SCHWELLE_CM` | 15 | so viel näher als die Grundlinie gilt als belegt |
| `FREIGABE_MS` | 20 s | so lange gilt eine ungenutzte Freigabe |
| `DURCHGANG_ENDE_MS` | 2 s | so lange frei nach dem Durchgehen, dann wieder scharf |
| `EINGABE_TIMEOUT_MS` | 5 s | angefangene PIN verfällt |
| `MAX_FEHLVERSUCHE` | 5 | Fehlversuche bis zur Sperre |
| `SPERRE_MS` | 60 s | Sperrdauer |
| `BESTAETIGUNGEN` | 2 | übereinstimmende Messungen in Folge, bis ein Sensor umschaltet; 1 = aus |
| `MESS_INTERVALL_MS` | 50 ms | Abstand zwischen zwei Messungen (reihum) |
| `ECHO_TIMEOUT_US` | 12 ms | so lange wird auf ein Echo gewartet (≈ 2 m) |
| `ADR_KEYPAD` / `ADR_IO` | `0x20` / `0x21` | I²C-Adressen der Expander |

Kameraknoten, oben in `kameraknoten.ino`:

| Einstellung | Standard | Bedeutung |
|---|:---:|---|
| `WLAN_SSID` / `WLAN_PASSWORT` | – | Zugangsdaten (nur 2,4 GHz) |
| `DASHBOARD_PW` | `geheim` | Passwort fürs Freischalten – unbedingt ändern |
| `MDNS_NAME` | `alarmanlage` | Name im Netz → `http://alarmanlage.local` |
| `NTFY_THEMA` | `alarmanlage-…` | Thema für Push über ntfy; leer = aus |
| `PUSH_KLINGEL_PAUSE_MS` | 15 s | höchstens eine Klingel-Meldung pro … |
| `START_GROESSE` | 800 × 600 | Auflösung beim Start |
| `START_QUALITAET` | 12 | JPEG-Qualität beim Start (10 = sehr gut … 63 = grob) |
| `XCLK_HZ` | 20 MHz | Kameratakt; bei Bildstreifen oder Aussetzern 16 MHz |
| `KLINGEL_ANZEIGE_MS` | 60 s | so lange steht „Es hat geklingelt“ im Dashboard |
| `WLAN_NEUSTART_MS` | 45 s | so lange ohne WLAN, dann Neustart |

---

## ⚠️ Grenzen

Das ist ein **Funktionsmuster**, keine zertifizierte Sicherheitsanlage.

- Das Dashboard läuft über **HTTP**. **Nicht per Portweiterleitung ins Internet freigeben** – für Zugriff von unterwegs WireGuard oder Tailscale nutzen.
- PIN, WLAN-Passwort, Dashboard-Passwort und ntfy-Thema stehen im Klartext im Code.
- Das Dashboard-Passwort steht beim Freischalten in der Adresse (`/freigeben?pw=…`) und damit im Browserverlauf.
- Das Kamerabild sieht jeder im WLAN ohne Passwort, und die Kamera-Einstellungen kann jeder im WLAN ändern; geschützt ist nur das Freischalten.
- Eine Sabotage (Sensor abgedeckt oder abgesteckt) erkennt die Anlage nicht.
- Der Buzzer ist ein Signalgeber, keine Sirene.
- Bei Stromausfall ist die Anlage aus.
- Ultraschall reagiert auf Temperatur; die Grundlinie kann driften.
- Nichts wird dauerhaft gespeichert, Fotos gibt es nur in den Push-Meldungen.
- Push-Meldungen prüfen das Server-Zertifikat nicht (`setInsecure()`) – verschlüsselt, aber nicht gegen gezieltes Dazwischenschalten geschützt.

Ideen für Ausbaustufen (Sabotageschutz, Sirene per Relais, Status-LED,
Nachtmodus, Gäste-PIN, Bilder auf SD, Türkontakt) stehen in der
[Projektdokumentation](neu/projektdokumentation.md#11-ausbaustufen).

---

## 📁 Projektstruktur

```
Alarmanlage/
├── README.md                    ← diese Datei
├── LIESMICH.md                  Kurzüberblick: wo liegt was
├── Alarmanlage Schaltplan.png   Schaltplan
├── abgabe/                      Abgabe Lernfeld 7
│   ├── Alarmanlage_Projektdokumentation.docx / .pdf
│   ├── Alarmanlage_Praesentation.pptx
│   └── quellcode/               beide Sketche, Zugangsdaten durch Platzhalter ersetzt
├── docs/
│   ├── bilder/                  Renderings der 3D-Modelle
│   ├── modelle/                 STL-Dateien (in GitHub drehbar)
│   └── modelle_erzeugen.py      Generator für Modelle und Bilder
├── neu/                         ✅ aktueller Stand
│   ├── alarmanlage_hauptknoten/ Sketch ESP8266
│   ├── kameraknoten/            Sketch ESP32-CAM (eine Datei)
│   ├── anleitung.md             Kurzfassung Verkabelung
│   ├── steckanleitung.md        Kabel für Kabel
│   └── projektdokumentation.md  ausführliche Doku
└── CameraWebServerScript/       Espressif-Beispiel, nur zum Kameratest
```

Ältere Stände (ESP-NOW-Variante, Archiv) stehen nur noch im Git-Verlauf.
 
---

<div align="center">

Nico Arndt · Mats Packruhn · AIFS51 · Lernfeld 7 · Projekt Alarmanlage

</div>
