# Projekt Alarmanlage – wo liegt was

**Aktueller Stand: Ordner `neu`.**

| Was | Datei |
|---|---|
| Sketch ESP8266 (Hauptknoten) | `neu/alarmanlage_hauptknoten/alarmanlage_hauptknoten.ino` |
| Sketch ESP32-CAM (Kameraknoten) | `neu/kameraknoten/kameraknoten.ino` |
| Ausführliche Doku | `neu/projektdokumentation.md` |
| Kurzfassung Verkabelung | `neu/anleitung.md` |
| Steckanleitung Kabel für Kabel | `neu/steckanleitung( neu.md` |

Sonst noch:

- `CameraWebServerScript/` – Espressif-Beispiel, **nur zum Kameratest**.
  Spricht nicht mit dem Hauptknoten; für die Anlage kommt
  `kameraknoten.ino` auf den ESP32-CAM.
- `Mats,Nico/` – alte Variante mit zwei ESP8266 und ESP-NOW.
- `Claude outputs/` – Blockschaltbild und Verkabelungsliste für Cirkit Designer.
- `archiv/` – ältere Stände, nicht mehr verwenden.
  `archiv/vor_2026-09-29/` ist der Stand von `neu` vor den Korrekturen vom
  29.09.2026.
