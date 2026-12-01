# Projektverlauf

Wie die Alarmanlage entstanden ist, welche Wege wir ausprobiert und welche wir
wieder verworfen haben. Zusammengestellt aus dem Git-Verlauf. Alle hier
genannten Zwischenstände lassen sich dort weiter aufrufen.

```mermaid
timeline
    title Alarmanlage · Lernfeld 7
    bis 29.09. : Erste Fassungen : zwei ESP8266 mit ESP-NOW-Funk
    06.10. : Repository angelegt : Hauptknoten ESP8266 + Kameraknoten ESP32-CAM : Kabelverbindung statt Funk
    27.10. : Aufgeräumt : Push über Telegram : Stream stabilisiert
    10.11. : Funktionierende Fassung : Webserver auf zwei Kernen : Push zurück auf ntfy
    17.11. : Buzzer direkt am ESP : Alarm endet nur durch Freigabe : Doku und Präsentation
    01.12. : Abgabefassung : README und Feinschliff : Sabotageerkennung, POST, secrets.h
```

## Die Stationen

### Bis 29.09. – erste Fassungen mit Funk

Die ersten Entwürfe arbeiteten mit **zwei ESP8266**, einem Sensorknoten und
einem Keypadknoten, die über **ESP-NOW** (Funk ohne Router) miteinander
sprachen.

### 06.10. – zwei Knoten mit klarer Aufgabenteilung

Neuer Aufbau mit einem **Hauptknoten (ESP8266)** für die komplette Alarmlogik
und einem **Kameraknoten (ESP32-CAM)** für Kamera, Klingel und Dashboard. Die
Boards sind über eine **serielle Leitung** verbunden statt über Funk.

> **Warum kein Funk mehr?** Außenkasten und Türrahmen liegen keinen Meter
> auseinander, ein Kabel ist da einfacher und zuverlässiger. ESP-NOW würde
> sich erst lohnen, wenn die Strecke für I²C zu lang wird.

Am selben Tag folgten mehrere Sicherheitsverbesserungen: eine
überlaufsichere Tastenfeld-Sperre, eine Sperre nach falschen
Dashboard-Passwörtern, die Anzeige „Anlage nicht verbunden“ und ein Alarm,
wenn ein Sensor kein Echo mehr liefert.

### 27.10. – aufräumen und stabilisieren

- Alte Stände (Archiv, ESP-NOW-Variante, Notizen) aus dem Repository
  entfernt. Sie stehen weiter im Git-Verlauf.
- Push-Meldungen von ntfy auf **Telegram** umgestellt.
- Livebild stabilisiert: WLAN-Energiesparen aus, automatisches
  Neuverbinden, ein Wächter startet die Kamera neu, wenn sie hängt.
- WLAN-Sendeleistung einstellbar gemacht, um Unterspannung am ESP32-CAM zu
  vermeiden.

### 10.11. – die funktionierende Fassung

Nach einem Versuch, mehrere Stände zusammenzuführen, ging es zuerst zurück
auf den Stand vom 27.10. Danach wurde die **getestete, funktionierende
Fassung** beider Knoten übernommen:

- Dashboard und Livebild laufen auf **zwei getrennten Webservern auf zwei
  Prozessorkernen**, damit sich Bedienung und Stream nicht gegenseitig
  ausbremsen.
- **Plausibilisierung** der Sensorwerte und **laufzeitunabhängiger
  PIN-Vergleich** im Hauptknoten.
- Push wieder über **ntfy**: kein Konto, kein Token, Foto direkt in der
  Meldung.

### 17.11. – Feinschliff an der Hardware

- Buzzer wieder **direkt am RX-Pin** des ESP8266. Dafür öffnet der Sketch
  den seriellen Monitor nur zum Senden.
- **Ein Alarm endet nur noch durch eine Freigabe**: PIN, Innentaster oder
  Dashboard. Wer unerlaubt durchgeht, soll den Alarm nicht einfach aussitzen
  können.
- Projektdokumentation und Präsentation angelegt.

### 01.12. – Abgabefassung und Ausbau

- Quellcode-Fassung für die Abgabe, Zugangsdaten durch Platzhalter ersetzt.
- README mit Banner, Diagrammen und 3D-Modellen.
- **Sabotageerkennung zurückgeholt:** Sie war beim Wechsel auf die
  funktionierende Fassung am 10.11. verloren gegangen.
- **Freigabe per POST** statt Passwort in der Adresse.
- **Zugangsdaten in `secrets.h`**, nicht mehr im Repository.
- **Automatischer Build-Test:** GitHub kompiliert bei jeder Änderung beide
  Sketche.

## Was wir dabei gelernt haben

- **Sicherheitsfunktion und Komfort trennen.** Dass die Alarmlogik ohne
  WLAN auskommt, war die wichtigste Entscheidung im ganzen Projekt.
- **Zurückgehen ist kein Rückschritt.** Mit Git konnten wir
  Fehlentwicklungen gefahrlos verwerfen und auf einen funktionierenden Stand
  zurückspringen.
- **Beim Zusammenführen geht leicht etwas verloren.** Die
  Sabotageerkennung vom 06.10. ist beim Austausch des Codes am 10.11.
  unbemerkt verschwunden. Ein Testprotokoll ([`TESTPROTOKOLL.md`](TESTPROTOKOLL.md))
  hätte das sofort gezeigt.
