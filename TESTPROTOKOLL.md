# Testprotokoll

Systematische Prüfung der Alarmanlage am fertigen Aufbau. Jeder Test hat ein
erwartetes Ergebnis. In die Spalte **Ergebnis** kommt nach der Durchführung
✅ (bestanden) oder ❌ (nicht bestanden, mit kurzer Notiz).

**Getestet am:** ____________ **von:** ____________ **Firmware-Stand (Commit):** ____________

Vorbereitung: beide Boards per USB versorgt, serieller Monitor des
Hauptknotens auf 115200 Baud, Dashboard im Browser offen, ntfy-App
abonniert.

## A · Automatisch

| Nr. | Test | Erwartet | Ergebnis |
|:-:|---|---|:-:|
| A1 | Build-Test auf GitHub (Reiter „Actions“) | beide Sketche kompilieren, grüner Haken | |

## B · Hauptknoten allein (ohne Kamera)

| Nr. | Test | Erwartet | Ergebnis |
|:-:|---|---|:-:|
| B1 | Start mit freiem Durchgang | Monitor zeigt vier Grundlinien ≈ Rahmenbreite und „Gefundene I2C-Geraete:“ mit 0x20 und 0x21 | |
| B2 | Hand in eine Messlinie (je Sensor 1–4 einzeln) | `>> ALARM`, schnelles Piepen | |
| B3 | Alarm läuft, 60 s warten | Alarm hört **nicht** von selbst auf | |
| B4 | `1234#` während des Alarms | Bestätigungston, `>> FREI`, langsames Piepen | |
| B5 | Im Zustand FREI durchgehen | kein Alarm; 2 s nach dem Durchgang `Durchgang beendet`, `>> SCHARF` | |
| B6 | `1234#`, nicht durchgehen | nach 20 s `Freigabe abgelaufen`, `>> SCHARF` | |
| B7 | Innentaster drücken | Bestätigungston, `>> FREI` | |
| B8 | 5× falsche PIN | Tastenfeld 60 s gesperrt, Innentaster funktioniert weiter | |
| B9 | Angefangene PIN, 5 s warten | `Eingabe verworfen (Timeout)` | |
| B10 | Zügig durch die Tür gehen | Alarm wird ausgelöst (Reaktionszeit ≤ 0,4 s) | |
| B11 | **Sabotage:** Anlage scharf, einen Sensor direkt vor der Linse abdecken | nach ≈ 3 s `SABOTAGE: Sensor n …`, `>> ALARM` | |
| B12 | **Sabotage:** Echo-Draht eines Sensors abziehen | nach ≈ 3 s `SABOTAGE: Sensor n …`, `>> ALARM` | |
| B13 | Nach B12 freigeben, Draht abgezogen lassen | kein weiterer Sabotage-Alarm (einmal je Störung); nach dem Wiederanstecken ist der Sensor wieder überwacht | |

## C · Gesamtanlage

| Nr. | Test | Erwartet | Ergebnis |
|:-:|---|---|:-:|
| C1 | Dashboard öffnen (`http://alarmanlage.local` oder IP) | Livebild läuft, Bildrate oben rechts | |
| C2 | Alarm am Türrahmen auslösen | Dashboard springt auf ALARM, Push mit Foto aufs Handy | |
| C3 | Klingelknopf | dreifacher Ton, „Es hat geklingelt“ im Dashboard, Push mit Foto | |
| C4 | Freischalten im Dashboard mit richtigem Passwort | `>> FREI` am Hauptknoten, Bestätigungston | |
| C5 | Freischalten mit falschem Passwort, 5× | „Passwort falsch.“, danach 60 s gesperrt | |
| C6 | Browserverlauf nach C4 prüfen | Passwort taucht **nicht** in der Adresse auf (POST) | |
| C7 | Draht an GPIO13 abziehen | nach ≈ 8 s „Anlage nicht verbunden“, Push-Warnung | |
| C8 | **USB vom ESP32-CAM abziehen** | Alarmanlage läuft unverändert weiter (wichtigster Test) | |
| C9 | ESP32-CAM stromlos lassen, Reset am Hauptknoten | Hauptknoten startet normal (mehrmals wiederholen) | |
| C10 | WLAN-Router aus, nach 1 min wieder an | Kameraknoten verbindet sich selbst neu bzw. startet nach 45 s neu | |

## Auffälligkeiten

| Nr. | Beobachtung | Ursache | Behoben durch |
|:-:|---|---|---|
| | | | |
