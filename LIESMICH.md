# Projekt Alarmanlage – wo liegt was

**Aktueller Stand: Ordner `neu`.**

| Was | Datei |
|---|---|
| Sketch ESP8266 (Hauptknoten) | `neu/alarmanlage_hauptknoten/alarmanlage_hauptknoten.ino` |
| Sketch ESP32-CAM (Kameraknoten) | `neu/kameraknoten/kameraknoten.ino` |
| Zugangsdaten Kameraknoten (WLAN, Passwort, ntfy-Thema) | oben im Konfigurationsblock von `neu/kameraknoten/kameraknoten.ino` – liegt im privaten Repo, vor einem Veröffentlichen durch Platzhalter ersetzen |
| Ausführliche Doku | `neu/projektdokumentation.md` |
| Kurzfassung Verkabelung | `neu/anleitung.md` |
| Steckanleitung Kabel für Kabel | `neu/steckanleitung.md` |

Sonst noch:

- `CameraWebServerScript/` – Espressif-Beispiel, **nur zum Kameratest**.
  Spricht nicht mit dem Hauptknoten; für die Anlage kommt
  `kameraknoten.ino` auf den ESP32-CAM.
- Ältere Stände (ESP-NOW-Variante, Archiv, Cirkit-Pläne) sind gelöscht und
  stehen nur noch im Git-Verlauf.
