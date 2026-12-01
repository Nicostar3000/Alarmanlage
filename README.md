<div align="center">

<picture>
  <source media="(prefers-color-scheme: dark)" srcset="docs/banner-dark.svg">
  <img src="docs/banner-light.svg" alt="Alarmanlage – Durchgangsüberwachung für den Türrahmen. 4 Messlinien, höchstens 0,4 s bis zum Alarm, 3 Freigabewege, 2 Knoten." width="100%">
</picture>

<br>

![Hauptknoten](https://img.shields.io/badge/Hauptknoten-ESP8266-E7352C?style=flat-square&logo=espressif&logoColor=white)
![Kameraknoten](https://img.shields.io/badge/Kameraknoten-ESP32--CAM-E7352C?style=flat-square&logo=espressif&logoColor=white)
![Arduino](https://img.shields.io/badge/Arduino_IDE-C%2B%2B-00979D?style=flat-square&logo=arduino&logoColor=white)
![Push](https://img.shields.io/badge/Push-ntfy-317F6F?style=flat-square&logo=ntfy&logoColor=white)
![Status](https://img.shields.io/badge/Status-Funktionsmuster-D4A72C?style=flat-square)
[![Build](https://github.com/Nicostar3000/Alarmanlage/actions/workflows/build.yml/badge.svg)](https://github.com/Nicostar3000/Alarmanlage/actions/workflows/build.yml)

**Nico Arndt · Mats Packruhn** — Klasse AIFS51 · Lernfeld 7 – Cyber-Physische Systeme

[Überblick](#überblick) · [Architektur](#architektur) · [Ablauf](#ablauf) · [Hardware](#hardware) · [Inbetriebnahme](#inbetriebnahme) · [Dashboard](#web-dashboard) · [Grenzen](#grenzen-und-sicherheit)

</div>

<br>

## Überblick

<table>
<tr>
<td width="42%" valign="top">
<img src="docs/bilder/01_gesamt_aussen.png" alt="3D-Modell der Alarmanlage am Türrahmen, Ansicht von außen">
</td>
<td width="58%" valign="top">

Vier Ultraschallsensoren spannen **vier unsichtbare Messlinien** quer durch die
Türöffnung. Wer sie durchquert, ohne dass die Anlage vorher freigeschaltet
wurde, löst **innerhalb von 0,4 Sekunden Alarm** aus.

Freigeschaltet wird auf drei Wegen:

| | Weg | Wie |
|:-:|---|---|
| 🔢 | **Von außen** | PIN am 4×4-Tastenfeld |
| 🔘 | **Von innen** | Taster an der Innenseite |
| 🌐 | **Aus der Ferne** | Web-Dashboard mit Live-Kamera, nachdem geklingelt wurde |

Klingel und Alarm schicken eine **Push-Meldung mit Foto** aufs Handy.

</td>
</tr>
</table>

> [!IMPORTANT]
> **Die zentrale Design-Entscheidung:** Die komplette Alarmlogik läuft auf dem
> Hauptknoten – ohne WLAN, ohne Server, ohne Cloud. Fallen Router oder Kamera aus,
> überwacht und alarmiert die Anlage unverändert weiter. Das Dashboard ist Komfort,
> keine Voraussetzung.

### Was das Projekt technisch ausmacht

<table>
<tr>
<td width="50%" valign="top">

**🛡️ Ausfallsicher by Design**<br>
Sicherheitsfunktion und Komfortfunktionen sind auf zwei Boards getrennt.
Der Kameraknoten darf abstürzen – die Tür bleibt überwacht. Ein Sensor,
der zugeklebt oder abgesteckt wird, löst nach 3 s **Sabotage-Alarm** aus.

</td>
<td width="50%" valign="top">

**🎯 Keine Fehlalarme durch Streuechos**<br>
Ein Sensor schaltet erst um, wenn **zwei Messungen in Folge** übereinstimmen.
Erkannt wird die Abweichung von einer beim Start gemessenen Grundlinie.

</td>
</tr>
<tr>
<td width="50%" valign="top">

**🔁 Sensoren stören sich nicht gegenseitig**<br>
Ein gemeinsamer Trigger-Pin, gemessen wird **reihum** im 50-ms-Takt.
Kein Sensor hört das Echo eines anderen.

</td>
<td width="50%" valign="top">

**📌 Sparsam mit Pins**<br>
Zwei **PCF8574-Expander** holen Tastenfeld und Innentaster auf den I²C-Bus:
2 Leitungen statt 9 GPIOs. Spannungsteiler schützen die 3,3-V-Eingänge.

</td>
</tr>
</table>

<br>

## Architektur

Zwei Knoten mit klarer Rollenverteilung, verbunden über eine **serielle
Zwei-Draht-Verbindung** – kein Funk, kein Broker, kein Raspberry Pi.

```mermaid
flowchart LR
    subgraph HK["🧠 Hauptknoten · ESP8266"]
        direction TB
        S["4× HC-SR04<br/>Ultraschall"] --> LOGIK
        KP["4×4-Tastenfeld"] --> PCF["2× PCF8574<br/>I²C-Expander"]
        TI["Innentaster"] --> PCF
        PCF --> LOGIK["Alarmlogik<br/>Zustandsmaschine"]
        LOGIK --> BZ["🔔 Buzzer"]
    end

    subgraph KK["📷 Kameraknoten · ESP32-CAM"]
        direction TB
        CAM["Kamera"] --> WEB["Dashboard<br/>+ Livebild"]
        KL["Klingelknopf"] --> WEB
    end

    HK <-->|"UART<br/>TX · RX · GND"| KK
    WEB <-->|WLAN| BROWSER["💻 Browser"]
    WEB -->|Internet| PUSH["📱 ntfy-Push"]

    classDef core fill:#E7352C,stroke:#B0241D,color:#fff
    classDef ext fill:#317F6F,stroke:#24605A,color:#fff
    class LOGIK core
    class BROWSER,PUSH ext
```

| Knoten | Board | Verantwortung |
|---|---|---|
| **Hauptknoten** | ESP8266 (NodeMCU) | Sensoren, Tastenfeld, Innentaster, Buzzer – **die gesamte Alarmlogik** |
| **Kameraknoten** | ESP32-CAM (AI-Thinker) | Kamera, Klingelknopf, Web-Dashboard, Push-Meldungen |

**Warum zwei Boards?** Der ESP8266 hat weder genug RAM noch eine
Kameraschnittstelle. Die Trennung macht gleichzeitig die Sicherheitsfunktion
unabhängig vom WLAN.

<br>

## Ablauf

### Zustandsmaschine

```mermaid
stateDiagram-v2
    direction LR
    [*] --> SCHARF: Start · Grundlinie messen
    SCHARF --> ALARM: Messlinie unterbrochen
    SCHARF --> FREI: PIN · Innentaster · Dashboard
    ALARM --> FREI: PIN · Innentaster · Dashboard
    FREI --> SCHARF: durchgegangen + 2 s frei<br/>oder 20 s ungenutzt
```

### Szenario: Besuch klingelt, Freigabe vom Handy

```mermaid
sequenceDiagram
    autonumber
    actor B as Besuch
    participant K as Kameraknoten
    participant H as Hauptknoten
    actor N as Bewohner (Handy)
    B->>K: drückt Klingelknopf
    K->>H: Klingel-Ereignis
    H-->>B: 🔔 dreifacher Ton
    K->>N: 📱 Push mit Foto
    N->>K: öffnet Dashboard, sieht Livebild
    N->>K: Freigabe mit Passwort
    K->>H: FREIGEBEN
    H-->>B: ✅ Bestätigungston – Zustand FREI
    B->>H: geht durch die Tür
    Note over H: 2 s frei → wieder SCHARF
```

<details>
<summary><b>Alle Situationen im Detail</b></summary>
<br>

| Situation | Reaktion |
|---|---|
| Anlage scharf, jemand geht durch | 🔊 Alarm – schnelles Piepen, bis jemand freigibt, plus Push mit Foto |
| Richtige PIN | ✅ Bestätigungston, Zustand **FREI** |
| Freigabe während ALARM | Alarm aus, direkt **FREI** |
| Zustand FREI | langsames Piepen als Erinnerung, dass gerade nicht überwacht wird |
| Durchgang benutzt | 2 s nachdem die Linien wieder frei sind → **SCHARF** |
| Freigabe ungenutzt | nach 20 s → **SCHARF** |
| 5× falsche PIN | nur das Tastenfeld ist 60 s gesperrt – Innentaster und Dashboard funktionieren weiter |
| 5× falsches Dashboard-Passwort | Freischalten im Dashboard 60 s gesperrt |
| Klingelknopf | 🔔 dreifacher Ton, Hinweis im Dashboard, Push mit Foto |
| Sensor liefert 3 s kein Echo (abgedeckt, abgesteckt) | 🛡️ Sabotage-Alarm – einmal je Störung |
| Hauptknoten antwortet nicht | Dashboard zeigt „Anlage nicht verbunden“, Push-Warnung |

</details>

<details>
<summary><b>So misst die Anlage</b></summary>
<br>

- **Reihum statt gleichzeitig:** Alle vier Sensoren teilen sich einen Trigger-Pin. Alle 50 ms misst ein Sensor, jeder einzelne also alle 200 ms.
- **Grundlinie statt fester Abstand:** Beim Start wird die leere Türöffnung vermessen (Durchgang dabei freihalten). Ausgewertet wird nur die Abweichung davon.
- **Plausibilisierung:** Ein Sensor wechselt erst auf „belegt“ (oder zurück), wenn zwei Messungen hintereinander übereinstimmen. Ein einzelnes Streuecho löst nichts aus; Alarm kommt spätestens 0,4 s nach dem Betreten.
- **Kurzer Echo-Timeout:** höchstens 12 ms (≈ 2 m Reichweite) – der Programmablauf bleibt flüssig.

</details>

<br>

## Hardware

### 3D-Modelle

<table>
<tr>
<td align="center" width="25%"><img src="docs/bilder/01_gesamt_aussen.png" alt="Außenseite"><br><sub><b>Außenseite</b></sub></td>
<td align="center" width="25%"><img src="docs/bilder/02_gesamt_innen.png" alt="Innenseite"><br><sub><b>Innenseite</b></sub></td>
<td align="center" width="25%"><img src="docs/bilder/04_front_sensorhoehen.png" alt="Sensorhöhen"><br><sub><b>Sensorhöhen</b></sub></td>
<td align="center" width="25%"><img src="docs/bilder/05_aussenkasten.png" alt="Außenkasten" width="60%"><br><sub><b>Außenkasten</b></sub></td>
</tr>
</table>

Alle vier Sensoren sitzen auf **einer** Rahmenseite und messen waagerecht zur
gegenüberliegenden Zarge – so werden Erwachsene, Kinder und geduckte Personen
gleichermaßen erfasst:

| Sensor | Höhe | Erfasst |
|:-:|:-:|---|
| 4 | 150 cm | Oberkörper / Kopf |
| 3 | 110 cm | Rumpf |
| 2 | 70 cm | Hüfte / Kinder |
| 1 | 30 cm | Beine, geduckte Personen |

> [!TIP]
> GitHub zeigt STL-Dateien als **drehbares 3D-Modell** an – einfach anklicken:
> [Gesamtmodell](docs/modelle/alarmanlage_gesamt.stl) ·
> [Messlinien](docs/modelle/messlinien.stl) ·
> [Türrahmen](docs/modelle/tuerrahmen_mit_sensoren.stl) ·
> [Außenkasten](docs/modelle/aussenkasten.stl) ·
> [Innenseite](docs/modelle/innenseite.stl) ·
> [HC-SR04](docs/modelle/sensor_hcsr04.stl) ·
> [ESP32-CAM](docs/modelle/esp32cam_modul.stl) ·
> [Breadboard](docs/modelle/breadboard_hauptknoten.stl)
>
> Erzeugt mit [`docs/modelle_erzeugen.py`](docs/modelle_erzeugen.py)
> (`python docs/modelle_erzeugen.py docs`, benötigt `numpy`, `matplotlib`, `pillow`).
> Vereinfachte, grob maßstäbliche Darstellungen.

### Schaltplan

<div align="center">
<img src="Alarmanlage%20Schaltplan.png" alt="Schaltplan der Alarmanlage" width="90%"><br>
<sub>Erstellt mit Cirkit Designer · Kabel-für-Kabel-Anleitung: <a href="neu/steckanleitung.md"><code>neu/steckanleitung.md</code></a></sub>
</div>

> [!WARNING]
> - **Alle GND verbinden**, auch die der beiden Boards.
> - **PCF8574 an 3,3 V, nicht an 5 V** – sonst liegen 5 V auf dem I²C-Bus und der ESP stirbt.
> - An der ESP32-CAM **nur den GND neben 5V** nutzen, `IO12` frei lassen.
> - `D3`/`D4` sind Boot-Pins: beide Boards aus derselben Quelle versorgen.
> - Vor jedem Upload auf den NodeMCU die Drähte an `RX` (Buzzer) und `D3` abziehen.
> - Vor jeder Änderung an der Verkabelung **USB abziehen**.

<details>
<summary><b>Pinbelegung Hauptknoten (NodeMCU)</b></summary>
<br>

| NodeMCU | GPIO | Verbunden mit |
|:-:|:-:|---|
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

Der Buzzer hängt direkt am NodeMCU (`S` an `RX`, `+` an `3V3`, `−` an GND).
Der Sketch öffnet den seriellen Monitor nur zum Senden (`SERIAL_TX_ONLY`),
deshalb ist `RX` frei.

**I²C-Expander**

| Expander | Adresse | Aufgabe |
|:-:|:-:|---|
| #1 | `0x20` | 4×4-Tastenfeld (P0–P3 Zeilen, P4–P7 Spalten) |
| #2 | `0x21` | Innentaster an P1 (P0, P2–P7 frei) |

Je nach Modul-Bauform `0x27` / `0x26` – maßgeblich ist die Startausgabe „Gefundene I2C-Geräte“.

**Spannungsteiler für die Echo-Leitungen (×4)** – HC-SR04 liefert 5 V, der ESP8266 verträgt 3,3 V:

```
HC-SR04 ECHO ──[ 1 kΩ ]──┬── NodeMCU (D5 / D6 / D7 / D0)
                         │
                      [ 2 kΩ ]
                         │
                        GND
```

</details>

<details>
<summary><b>Pinbelegung Kameraknoten (ESP32-CAM)</b></summary>
<br>

| ESP32-CAM | Verbunden mit |
|:-:|---|
| `GPIO15` | Klingelknopf (gegen GND) |
| `GPIO13` (RX) | ← NodeMCU `D4` |
| `GPIO14` (TX) | → NodeMCU `D3` |
| `GND` (**neben 5V**) | gemeinsame Masse |
| `5V` | 5 V von der `5V`-Buchse des USB-Adapters |

Zum Hochladen sitzt die Kamera auf ihrem USB-Adapter (ESP32-CAM-MB), im Betrieb
ist sie einzeln verkabelt; Strom liefert weiter der Adapter über seine Buchsen
`5V` und `GND`.

</details>

<details>
<summary><b>Teileliste</b></summary>
<br>

| Teil | Anzahl | Zweck |
|---|:-:|---|
| ESP8266MOD (NodeMCU) | 1 | Hauptknoten |
| ESP32-CAM (AI-Thinker) + USB-Adapter (ESP32-CAM-MB) | 1 | Kameraknoten |
| PCF8574-Portexpander | 2 | Tastenfeld; Innentaster |
| HC-SR04 Ultraschallsensor | 4 | Durchgangserkennung |
| 4×4-Matrix-Tastenfeld | 1 | PIN-Eingabe |
| Buzzer 3-Pin (KY-012, aktiv) | 1 | Signal- und Alarmton |
| Taster 4-polig | 2 | Innentaster, Klingelknopf |
| Widerstand 1 kΩ / 2 kΩ | je 4 | Spannungsteiler Echo |
| Breadboard | 1–2 | Aufbau |
| Jumperkabel M-M und M-W | 53 | Verkabelung |
| USB-Kabel (mit Datenleitungen) | 2 | Strom und Programmierung |

</details>

<br>

## Inbetriebnahme

1. **Boardpakete** für ESP8266 und ESP32 in der Arduino IDE installieren.
2. **Bibliotheken:** `Keypad` (Stanley/Brevig) und `Keypad_I2C` (Joe Young).
3. Hardware **schrittweise** aufbauen und nach jedem Abschnitt testen:
   I²C → Tastenfeld → Sensoren → Kameraknoten.
4. Sketches flashen:

   | Knoten | Sketch | Board in der IDE |
   |---|---|---|
   | Hauptknoten | [`alarmanlage_hauptknoten.ino`](neu/alarmanlage_hauptknoten/alarmanlage_hauptknoten.ino) | NodeMCU 1.0 (ESP-12E) |
   | Kameraknoten | [`kameraknoten.ino`](neu/kameraknoten/kameraknoten.ino) | AI Thinker ESP32-CAM · Partition **Huge APP (3MB No OTA/1MB SPIFFS)** · PSRAM **Enabled** |

5. **Zugangsdaten:** im Ordner `neu/kameraknoten` die Datei `secrets.example.h` kopieren, in `secrets.h` umbenennen und `WLAN_SSID`, `WLAN_PASSWORT`, `DASHBOARD_PW`, `NTFY_THEMA` eintragen. `secrets.h` wird nie hochgeladen.
6. **Ausfalltest:** USB vom ESP32-CAM abziehen – die Anlage muss unverändert weiterlaufen.
7. **Funktionstest:** durch die Tür gehen → Alarm. `1234#` am Tastenfeld → FREI, durchgehen → 2 s danach wieder SCHARF.
   Alle Prüfungen stehen im [Testprotokoll](TESTPROTOKOLL.md).

> [!NOTE]
> Den I²C-Bus prüft der Hauptknoten beim Start selbst („Gefundene I2C-Geräte“).
> Ein fertiger I²C-Scanner findet hier nichts, weil er SDA und SCL andersherum erwartet.
> Details, Fehlersuche und Stromversorgung: [Projektdokumentation](neu/projektdokumentation.md).

<br>

## Web-Dashboard

Erreichbar über die IP aus der Startausgabe des Kameraknotens oder unter
**`http://alarmanlage.local`**.

<!-- TODO: Screenshot des Dashboards einfügen, z. B. docs/bilder/10_dashboard.png
<div align="center"><img src="docs/bilder/10_dashboard.png" alt="Web-Dashboard" width="80%"></div>
-->

| Bereich | Inhalt |
|---|---|
| **Zustand** | Scharf · Freigegeben · ALARM – oder „Anlage nicht verbunden“, wenn der Hauptknoten 8 s schweigt |
| **Kamerabild** | Livebild (MJPEG, Port 81) mit Bildrate, solange die Seite sichtbar ist |
| **Tür freischalten** | mit Passwort; darüber 60 s lang „Es hat geklingelt“ |
| **Bild** | Auflösung bis 1600 × 1200, Qualität, Schnappschuss, Standardwerte |
| **Einstellungen** | Helligkeit, Kontrast, Weißabgleich, Belichtung, Spiegeln, Blitz-LED u. v. m. |
| **Technik** | Bildrate, freier RAM/PSRAM, WLAN-Stärke, Ergebnis der letzten Push-Meldung |

PIN und Zeiten stehen fest im Hauptknoten-Sketch. Kamera-Einstellungen gelten
bis zum nächsten Neustart (danach 800 × 600, Qualität 12).

<details>
<summary><b>Tipps zu Stream und WLAN</b></summary>
<br>

- **Flüssigeres Bild:** kleinere Auflösung oder höhere Zahl bei „Qualität“ (stärkere Kompression).
- **Stream reißt ab?** Die Seite verbindet sich nach 2,5 s selbst neu; verdeckte Tabs pausieren den Stream.
- **WLAN:** automatische Neuverbindung, nach 45 s ohne WLAN Neustart. Nur 2,4 GHz – beim Handy-Hotspot entsprechend einstellen.
- **Ein Stream gleichzeitig:** Ein zweiter Browser wartet, bis der erste die Seite schließt oder in den Hintergrund legt.

</details>

<details>
<summary><b>HTTP-Schnittstelle</b></summary>
<br>

| Adresse | Zweck |
|---|---|
| `/` | Bedienseite |
| `:81/stream` | Livebild (MJPEG) |
| `/capture` | einzelnes JPEG |
| `/status` | Zustand, Verbindung, Klingel, Technik, Push (JSON) |
| `/einstellungen` | alle Kamerawerte und Auflösungen (JSON) |
| `/control?var=…&val=…` | eine Kamera-Einstellung setzen |
| `/standard` | Kamera auf Standardwerte |
| `POST /freigeben` | Tür freischalten (`pw=…` im Rumpf, nicht in der Adresse) |

</details>

### Push-Meldungen

Bei Klingel und Alarm schickt der Kameraknoten über **[ntfy](https://ntfy.sh)**
eine Meldung **mit Foto** – kein Konto, kein Token. Antippen öffnet das
Dashboard (im eigenen WLAN).

1. App **ntfy** installieren (Android/iOS, kostenlos).
2. **+** tippen und das Thema aus `NTFY_THEMA` abonnieren – beliebig viele Personen können dasselbe Thema abonnieren.
3. Einmal klingeln. Das Ergebnis steht im Dashboard unter „Technik“ (`Push ok` / `Push Fehler …`).

> [!CAUTION]
> Wer den Themennamen kennt, liest mit. Einen langen, zufälligen Namen wählen.

E-Mail ist bewusst nicht dabei: sie braucht ein Mailkonto mit App-Passwort und
kommt oft verzögert an. Schritt für Schritt: [Projektdokumentation, Abschnitt 7](neu/projektdokumentation.md#7-dashboard-und-push-meldungen).

<br>

## Konfiguration

<details>
<summary><b>Hauptknoten</b> – Konfigurationsblock in <code>alarmanlage_hauptknoten.ino</code></summary>
<br>

| Einstellung | Standard | Bedeutung |
|---|:-:|---|
| `PIN_CODE` | `1234` | PIN am Tastenfeld |
| `SCHWELLE_CM` | 15 | so viel näher als die Grundlinie gilt als belegt |
| `FREIGABE_MS` | 20 s | Gültigkeit einer ungenutzten Freigabe |
| `DURCHGANG_ENDE_MS` | 2 s | so lange frei nach dem Durchgehen, dann wieder scharf |
| `EINGABE_TIMEOUT_MS` | 5 s | angefangene PIN verfällt |
| `MAX_FEHLVERSUCHE` | 5 | Fehlversuche bis zur Sperre |
| `SPERRE_MS` | 60 s | Sperrdauer |
| `BESTAETIGUNGEN` | 2 | übereinstimmende Messungen bis zum Umschalten; 1 = aus |
| `MESS_INTERVALL_MS` | 50 ms | Abstand zwischen zwei Messungen (reihum) |
| `ECHO_TIMEOUT_US` | 12 ms | maximale Wartezeit auf ein Echo (≈ 2 m) |
| `SABOTAGE_MS` | 3 s | so lange ohne gültiges Echo, dann Sabotage-Alarm; 0 = aus |
| `ADR_KEYPAD` / `ADR_IO` | `0x20` / `0x21` | I²C-Adressen der Expander |

</details>

<details>
<summary><b>Kameraknoten</b> – <code>secrets.h</code> und Konfigurationsblock in <code>kameraknoten.ino</code></summary>
<br>

| Einstellung | Standard | Bedeutung |
|---|:-:|---|
| `WLAN_SSID` / `WLAN_PASSWORT` | – | Zugangsdaten (nur 2,4 GHz), in `secrets.h` |
| `DASHBOARD_PW` | – | Passwort fürs Freischalten, lang wählen, in `secrets.h` |
| `MDNS_NAME` | `alarmanlage` | → `http://alarmanlage.local` |
| `NTFY_THEMA` | – | Push-Thema, lang und zufällig; leer = aus; in `secrets.h` |
| `PUSH_KLINGEL_PAUSE_MS` | 15 s | Mindestabstand zwischen Klingel-Meldungen |
| `START_GROESSE` | 800 × 600 | Auflösung beim Start |
| `START_QUALITAET` | 12 | JPEG-Qualität (10 = sehr gut … 63 = grob) |
| `XCLK_HZ` | 20 MHz | Kameratakt; bei Bildstreifen 16 MHz |
| `KLINGEL_ANZEIGE_MS` | 60 s | Anzeigedauer „Es hat geklingelt“ |
| `WLAN_NEUSTART_MS` | 45 s | ohne WLAN → Neustart |

</details>

<br>

## Grenzen und Sicherheit

Das ist ein **Funktionsmuster**, keine zertifizierte Sicherheitsanlage. Die
bekannten Grenzen – was schon gelöst ist und was eine nächste Ausbaustufe lösen würde:

| Grenze | Lösung |
|---|---|
| Passwort stand beim Freischalten in der URL | ✅ **umgesetzt:** Freigabe per POST, Passwort im Rumpf |
| Zugangsdaten standen im Klartext im Code | ✅ **umgesetzt:** `secrets.h`, per `.gitignore` ausgeschlossen |
| Sensor abgedeckt oder abgesteckt wurde nicht erkannt | ✅ **umgesetzt:** Sabotage-Alarm nach 3 s ohne Echo |
| Dashboard nur über **HTTP**, Kamerabild für alle im WLAN sichtbar | HTTPS bzw. Zugriff nur über WireGuard/Tailscale, Login für alle Seiten |
| Buzzer ist Signalgeber, keine Sirene | Sirene über Relais |
| Bei Stromausfall aus | Akku-Pufferung |
| Ultraschall driftet mit der Temperatur | Grundlinie periodisch nachführen |
| Fotos nur in Push-Meldungen | Speicherung auf SD-Karte |
| Push ohne Zertifikatsprüfung (`setInsecure()`) | Root-Zertifikat von ntfy.sh einbinden |

> [!CAUTION]
> Das Dashboard **nie per Portweiterleitung ins Internet** freigeben.

Weitere Ideen (Nachtmodus, Gäste-PIN, Status-LED, Türkontakt):
[Projektdokumentation – Ausbaustufen](neu/projektdokumentation.md#11-ausbaustufen).

<br>

## Projektstruktur

<details>
<summary><b>Ordnerübersicht</b></summary>
<br>

```
Alarmanlage/
├── README.md                    diese Datei
├── LIESMICH.md                  Kurzüberblick: wo liegt was
├── TESTPROTOKOLL.md             alle Prüfungen zum Abhaken
├── PROJEKTVERLAUF.md            Zeitleiste und Entscheidungen
├── LICENSE                      MIT-Lizenz
├── .github/workflows/build.yml  automatischer Build-Test
├── Alarmanlage Schaltplan.png   Schaltplan
├── abgabe/                      Abgabe Lernfeld 7
│   ├── Alarmanlage_Projektdokumentation.docx / .pdf
│   ├── Alarmanlage_Praesentation.pptx
│   └── quellcode/               beide Sketche, ohne Zugangsdaten
├── docs/
│   ├── banner-dark.svg / banner-light.svg   Banner (Dark/Light)
│   ├── social-preview.png       Vorschaubild für Links
│   ├── qr-repo.png              QR-Code zum Repository
│   ├── bilder/                  Renderings der 3D-Modelle
│   ├── modelle/                 STL-Dateien (in GitHub drehbar)
│   └── modelle_erzeugen.py      Generator für Modelle und Bilder
├── neu/                         ✅ aktueller Stand
│   ├── alarmanlage_hauptknoten/ Sketch ESP8266
│   ├── kameraknoten/            Sketch ESP32-CAM + secrets.example.h
│   ├── anleitung.md             Kurzfassung Verkabelung
│   ├── steckanleitung.md        Kabel für Kabel
│   └── projektdokumentation.md  ausführliche Doku
└── CameraWebServerScript/       Espressif-Beispiel, nur zum Kameratest
```

Ältere Stände (ESP-NOW-Variante, Archiv) stehen nur noch im Git-Verlauf.

</details>

| 📄 Dokumentation | 🎤 Präsentation | 💾 Quellcode (Abgabe) | ✅ Testprotokoll | 🕒 Projektverlauf |
|:-:|:-:|:-:|:-:|:-:|
| [PDF](abgabe/Alarmanlage_Projektdokumentation.pdf) · [DOCX](abgabe/Alarmanlage_Projektdokumentation.docx) | [PPTX](abgabe/Alarmanlage_Praesentation.pptx) | [`abgabe/quellcode`](abgabe/quellcode) | [Ansehen](TESTPROTOKOLL.md) | [Ansehen](PROJEKTVERLAUF.md) |

<br>

---

<div align="center">
<sub><b>Nico Arndt · Mats Packruhn</b> · AIFS51 · Lernfeld 7 – Cyber-Physische Systeme · 2026 · <a href="LICENSE">MIT-Lizenz</a></sub>
</div>
