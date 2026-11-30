# Steckanleitung – Kabel für Kabel

Nico Arndt, Mats Packruhn · Klasse AIFS51 · Lernfeld 7

Jedes Kabel einzeln, in der Reihenfolge, in der du es stecken sollst.

**Grundregel: USB abziehen, bevor du irgendetwas umsteckst.**

---

## Wie das Breadboard verdrahtet ist

- Die **langen Schienen oben und unten** (rot/blau) sind über die ganze
  Länge durchverbunden.
- Im **Mittelfeld** ist jede **Spalte** aus 5 Löchern intern verbunden –
  senkrecht, nicht waagerecht.
- Die **Rille in der Mitte** trennt die obere von der unteren Hälfte.

Wichtig für alles Folgende: Jeder ESP-Pin steckt in einer Spalte. Die
restlichen freien Löcher **derselben Spalte** sind elektrisch derselbe Pin.
Wenn unten steht „an D1", heißt das: irgendein freies Loch in der Spalte, in
der der D1-Pin steckt.

## Aufteilung

| Ort | Belegung |
|---|---|
| Obere rote Schiene | 5 V (nur für die HC-SR04) |
| Obere blaue Schiene | GND |
| Untere blaue Schiene | GND |
| Untere rote Schiene | 3,3 V (Expander, Buzzer) |
| Zone 1, links | ESP8266 |
| Zone 2, Mitte | beide Portexpander |
| Zone 3, rechts | vier Spannungsteiler |

> **Die beiden roten Schienen niemals verbinden.** Oben liegen 5 V, unten
> 3,3 V. Kleb dir am besten einen Streifen Tape mit „5V" und „3V3" daneben.

---

## Zwei Sorten Jumper – nicht verwechseln

**Jumper-Kabel** sind die bunten Verbindungsdrähte. Davon brauchst du gut 50
Stück (Aufstellung am Ende):

- **Male-Male**: an beiden Enden ein Stift, für Breadboard zu Breadboard
- **Female-Male**: ein Stift, eine Buchse, für Module mit Stiftleiste
- **Female-Female**: zwei Buchsen, zum direkten Verbinden zweier Module

**Jumper-Kappen** sind die kleinen gelben Plastikklötzchen auf dem PCF8574.
Innen sitzt ein Metallbügel, der zwei Stifte kurzschließt. Damit stellst du
die I2C-Adresse ein – dazu gleich mehr.

---

## Wo die Pins am NodeMCU sitzen

Halte das Board so, dass die USB-Buchse nach links zeigt und du die
Bauteile von oben siehst. Dann stehen auf einer Längsseite:

```
D0  D1  D2  D3  D4  3V3  GND  D5  D6  D7  D8  RX  TX  GND  3V3
```

und auf der anderen:

```
A0  RSV RSV SD3 SD2 SD1 CMD SD0 CLK GND 3V3 EN  RST GND  VIN
```

Welche Seite oben und welche unten liegt, hängt davon ab, wie herum du das
Board eingesteckt hast – lies einfach die Beschriftung ab.

Du brauchst: **D0, D1, D2, D3, D4, D5, D6, D7, D8, RX, 3V3, GND, VIN**. An
`RX` hängt der Buzzer (Teil 7). `TX` bleibt frei – darüber läuft der serielle
Monitor.

---

## Teil 1 – Stromschienen (5 Kabel)

| Nr. | Von | Nach |
|---|---|---|
| 1 | ESP `3V3` | untere **rote** Schiene |
| 2 | ESP `GND` (einer davon) | untere **blaue** Schiene |
| 3 | ESP `VIN` | obere **rote** Schiene |
| 4 | ESP `GND` (ein zweiter) | obere **blaue** Schiene |
| 5 | untere **blaue** Schiene | obere **blaue** Schiene |

Kabel 5 verbindet die beiden Massen. Das ist erlaubt und nötig – Masse ist
Masse. Die beiden roten Schienen bleiben getrennt.

Der NodeMCU hat mehrere GND-Pins, nimm zwei verschiedene.

**Zwischentest:** USB anstecken, mit dem Multimeter messen. Untere rote
Schiene gegen blaue: 3,3 V. Obere rote gegen blaue: rund 5 V.

---

## Teil 2 – Adressen der Expander einstellen (kein Kabel)

Auf deinen Modulen steht `PCF8574T` – Adressbereich 0x20 bis 0x27.

Der 2×3-Block mit den gelben Kappen ist die Adressauswahl. Die obere
Kontaktreihe (mit dem `+`) hängt an VCC, die drei Reihen sind von oben nach
unten **A2, A1, A0**. Kappe drauf heißt HIGH, Kappe ab heißt LOW.

Ab Werk sind alle drei gesteckt, das ergibt 0x27.

| Expander | A2 | A1 | A0 | Adresse |
|---|---|---|---|---|
| #1 – Tastenfeld | Kappe | Kappe | Kappe | **0x27** |
| #2 – Innentaster | Kappe | Kappe | **abziehen** | **0x26** |

Also: **beim zweiten Expander die unterste gelbe Kappe abziehen** – die, die
am weitesten von der Beschriftung `A2` weg sitzt, direkt über dem Aufdruck
`PCF8574`. Mit den Fingernägeln gerade nach oben abziehen und aufheben.

Beim ersten Expander bleibt alles, wie es ist.

Diese beiden Adressen trägst du später im Sketch oben ein:

```cpp
const uint8_t ADR_KEYPAD = 0x27;
const uint8_t ADR_IO     = 0x26;
```

Im Sketch stehen ab Werk **0x20 und 0x21**. Das passt zur anderen Bauform
dieser Module: Dort hat jede Adresszeile drei Stifte, und die Kappe sitzt
entweder auf der „+“- oder auf der „−“-Seite. Alle drei auf „−“ ergibt 0x20;
beim zweiten Expander die A0-Kappe auf „+“ umgesetzt ergibt 0x21. Hast du
diese Bauform, lässt du die Werte im Sketch einfach stehen.

Welche Adressen wirklich herauskommen, zeigt dir Teil 5 – danach richtest du
dich.

---

## Teil 3 – Expander #1, Adresse 0x27 (4 Kabel)

Deine Module haben auf **beiden** Seiten eine Reihe `VCC GND SDA SCL`. Die
rechte ist ein Durchgang zum Weiterreichen – den nutzen wir gleich für
Expander #2.

Steck den Expander in Zone 2, ebenfalls **über die Rille**. Falls die
Stiftleiste nicht ins Brett passt, verkabel ihn stattdessen mit
Female-Male-Kabeln – die Verbindungen bleiben dieselben.

| Nr. | Von (Expander, linke Reihe) | Nach |
|---|---|---|
| 6 | `VCC` | untere rote Schiene (3,3 V) |
| 7 | `GND` | untere blaue Schiene |
| 8 | `SDA` | Spalte von ESP `D1` |
| 9 | `SCL` | Spalte von ESP `D2` |

Die A-Pins musst du nicht verkabeln, das erledigen die gelben Kappen.

---

## Teil 4 – Expander #2, Adresse 0x26 (4 Kabel)

Steck ihn daneben, ebenfalls über die Rille. Die Verbindungen holst du dir
von der **rechten** Reihe des ersten Expanders:

| Nr. | Von (Expander #2, linke Reihe) | Nach |
|---|---|---|
| 10 | `VCC` | `VCC` der rechten Reihe von Expander #1 |
| 11 | `GND` | `GND` der rechten Reihe von Expander #1 |
| 12 | `SDA` | `SDA` der rechten Reihe von Expander #1 |
| 13 | `SCL` | `SCL` der rechten Reihe von Expander #1 |

Beide hängen damit an denselben zwei Leitungen SDA und SCL – das ist bei I2C
so gewollt, deshalb brauchen sie ja unterschiedliche Adressen.

Wenn dir das Durchreichen zu unübersichtlich ist, kannst du Expander #2
genauso gut direkt an die Schienen und an D1/D2 hängen. Elektrisch ist das
dasselbe.

---

## Teil 5 – Erster echter Test

Jetzt nicht weiterstecken, sondern prüfen.

Flash schon jetzt `alarmanlage_hauptknoten.ino`, Monitor auf 115200 Baud. Der
Sketch durchsucht beim Start den I2C-Bus und listet unter „Gefundene
I2C-Geräte“ alle Adressen auf. Es müssen **0x27 und 0x26** erscheinen (bzw.
0x20 und 0x21 bei der Bauform mit drei Stiften). Dass die Sensoren noch
`KEIN ECHO` melden, ist hier egal.

> Nimm dafür **keinen** fertigen I2C-Scanner-Sketch. Der benutzt die
> Standard-Pins des ESP8266, SDA an D2 und SCL an D1 – hier ist es genau
> umgekehrt verkabelt, und der Scanner fände nichts. Der Hauptknoten-Sketch
> kennt die richtigen Pins und merkt sogar, wenn SDA und SCL vertauscht
> gesteckt sind.

Erscheint nichts:

- SDA oder SCL steckt nicht in der Spalte von D1 bzw. D2
- VCC nicht an der 3,3-V-Schiene
- GND vergessen

(Vertauschte SDA und SCL sind kein Grund – das erkennt der Sketch und meldet
`SDA und SCL sind vertauscht gesteckt - laeuft trotzdem`.)

Erscheint nur **eine** Adresse: entweder ist bei einem Expander die
Verkabelung nicht durchgekommen, oder du hast die Kappe beim falschen
Modul abgezogen und beide melden sich unter derselben Adresse.

Kommen ganz andere Zahlen als 0x27 und 0x26 heraus, ist das kein Problem –
trag einfach die tatsächlichen Werte in den Sketch ein. Hauptsache, sie sind
unterschiedlich.

Erst wenn zwei verschiedene Adressen dastehen, geht es weiter.

---

## Teil 6 – Tastenfeld (8 Kabel)

Das Tastenfeld hat eine flache Stiftleiste mit 8 Pins. Nimm
Female-Male-Kabel: Buchse aufs Keypad, Stift ins Brett – und zwar in die
Spalte des jeweiligen Expander-Pins.

Die Ausgänge P0 bis P7 sind bei deinen Modulen die lange gelbe Leiste an der
Oberkante. Schau auf die Rückseite, dort ist meist aufgedruckt, an welchem
Ende P0 sitzt.

Keypad-Pins mit der Beschriftung nach oben, von **links** gezählt:

| Nr. | Keypad-Pin | Nach Expander #1 |
|---|---|---|
| 14 | 1 | `P0` |
| 15 | 2 | `P1` |
| 16 | 3 | `P2` |
| 17 | 4 | `P3` |
| 18 | 5 | `P4` |
| 19 | 6 | `P5` |
| 20 | 7 | `P6` |
| 21 | 8 | `P7` |

Falls später falsche Tasten erkannt werden, sind Zeilen und Spalten
vertauscht. Dann nicht umstecken, sondern im Sketch die beiden
Vierergruppen `zeilenPins` und `spaltenPins` tauschen.

---

## Teil 7 – Buzzer und Innentaster (5 Kabel)

Buzzer (3 Pins: `S`, Mitte `+`, `−`). Er hängt **direkt am ESP**, nicht am
Expander:

| Nr. | Von | Nach |
|---|---|---|
| 22 | Buzzer `+` (Mitte) | untere rote Schiene (3,3 V) |
| 23 | Buzzer `−` | untere blaue Schiene |
| 24 | Buzzer `S` | Spalte von ESP `RX` |

Der Sketch schaltet `RX` auf HIGH, um den Buzzer einzuschalten. Er muss ein
**aktiver** Buzzer sein (KY-012, piept von selbst).

> **Vor jedem Upload Kabel 24 abziehen.** `RX` gehört beim Hochladen dem
> Programmer – mit dem Buzzer dran schlägt der Upload fehl.

`P0` von Expander #2 bleibt frei.

Innentaster (4-polig). Die vier Beine sind paarweise fest verbunden – nimm
zwei, die sich **diagonal** gegenüberliegen, dann liegst du garantiert
richtig:

| Nr. | Von | Nach |
|---|---|---|
| 25 | Taster, Bein 1 | Expander #2 `P1` |
| 26 | Taster, Bein 2 (diagonal) | untere blaue Schiene |

Steck den Taster mittig über die Rille, dann sind die Beinpaare sauber
getrennt.

---

## Teil 8 – Zweiter Test

Im Sketch `alarmanlage_hauptknoten.ino` zuerst die beiden Adresszeilen auf
deine Werte setzen, dann flashen. Monitor auf 115200 Baud.

Die Sensoren fehlen noch, deshalb meldet die Grundlinienmessung für alle
vier `KEIN ECHO`. Egal, das stört jetzt nicht.

Prüfen:

- Jede Taste einmal drücken → jedes Mal ein kurzer Piep
- `1234#` eingeben → dreistufiger Bestätigungston, im Monitor steht
  `PIN richtig - Freigabe`
- Innentaster drücken → derselbe Ton

Läuft das, ist die halbe Anlage fertig.

---

## Teil 9 – Spannungsteiler (Zone 3)

Vier Stück, für jeden Sensor einer. **Ohne die stirbt dein ESP.**

Such dir in Zone 3 vier Spaltenpaare, die du sonst nicht brauchst. Für
Sensor 1 zum Beispiel zwei benachbarte freie Spalten, nennen wir sie
**Spalte X** und **Spalte Y**.

So baust du einen Teiler:

| Nr. | Bauteil | Ein Bein | Anderes Bein |
|---|---|---|---|
| 27 | 1 kΩ | Spalte X | Spalte Y |
| 28 | 2 kΩ | Spalte Y | untere blaue Schiene |
| 29 | Kabel | Spalte Y | Spalte von ESP `D5` |

Das Echo-Kabel von Sensor 1 kommt später in **Spalte X**.

Der Gedanke dahinter: Die 5 V vom Sensor kommen in X an, teilen sich über
die beiden Widerstände auf, und an Y – dem Punkt dazwischen – bleiben rund
3,3 V übrig. Genau die gehen an den ESP.

Das Gleiche dreimal wiederholen, jeweils mit einem anderen Spaltenpaar:

| Teiler | Widerstände | Abgriff geht an |
|---|---|---|
| 1 | 1 kΩ + 2 kΩ | ESP `D5` |
| 2 | 1 kΩ + 2 kΩ | ESP `D6` |
| 3 | 1 kΩ + 2 kΩ | ESP `D7` |
| 4 | 1 kΩ + 2 kΩ | ESP `D0` |

Das sind zusammen 8 Widerstände und 4 Kabel, also Nummer 27 bis 38.

Achte darauf, dass sich die Beine benachbarter Teiler nicht berühren. Kürz
sie mit dem Seitenschneider, wenn es eng wird.

---

## Teil 10 – Die vier Sensoren (16 Kabel, Nr. 39 bis 54)

Jeder HC-SR04 hat vier Pins: `VCC`, `Trig`, `Echo`, `GND`. Alle mit
Female-Male-Kabeln.

**Für jeden der vier Sensoren gleich:**

| Von (Sensor) | Nach |
|---|---|
| `VCC` | obere rote Schiene (**5 V**) |
| `GND` | obere blaue Schiene |
| `Trig` | Spalte von ESP `D8` |

**Und jeweils unterschiedlich:**

| Sensor | `Echo` nach |
|---|---|
| 1 | Spalte X von Teiler 1 |
| 2 | Spalte X von Teiler 2 |
| 3 | Spalte X von Teiler 3 |
| 4 | Spalte X von Teiler 4 |

Zu den Trigger-Leitungen: Die Spalte von `D8` hat neben dem ESP-Pin noch
vier freie Löcher – genau die vier Trigger passen dort hinein. Wird es zu
eng, leg erst ein Kabel von `D8` in eine freie Spalte und steck die vier
Trigger dort zusammen.

**Das Echo darf nie direkt an den ESP.** Es geht immer erst in Spalte X, also
in den Widerstand hinein.

---

## Teil 11 – Kameraknoten (7 Kabel)

Geflasht wird `kameraknoten/kameraknoten.ino` (eine einzige Datei) – nicht das
`CameraWebServer`-Beispiel, das spricht nicht mit dem Hauptknoten.

Zum Hochladen sitzt die Kamera auf ihrem USB-Adapter. Für den Betrieb nimmst
du sie ab – auf dem Adapter kommst du nicht an die Pins.

**Die Pins der Kamera.** Die Beschriftung steht auf der Rückseite; eine Reihe
beginnt mit `5V`, die andere mit `3V3`:

```
Reihe mit 5V                         Reihe mit 3V3
────────────────────────────────     ────────────────────────────────
5V    ← Kabel 60                     3V3   frei  (nie 5 V hier!)
GND   ← Kabel 59                     IO16  frei
IO12  FREI LASSEN!                   IO0   frei
IO13  ← Kabel 57                     GND   NICHT benutzen!
IO15  ← Kabel 55                     VCC   frei  (ist ein Ausgang)
IO14  ← Kabel 58                     U0R   nur für den Monitor, siehe unten
IO2   frei                           U0T   nur für den Monitor, siehe unten
IO4   frei  (Blitz-LED)              GND   frei
```

> **Nur den GND neben 5V benutzen.** Der mit GND beschriftete Pin zwischen
> IO0 und VCC ist bei manchen Boards kein Masse-Pin. Steckt dort ein
> GND-Kabel, startet die Kamera nicht – auf dem Adapter merkt man davon
> nichts.
>
> **IO12 frei lassen.** Er liegt direkt neben IO13. Rutscht Kabel 57 einen
> Pin zu weit, startet die Kamera nicht.

**Strom zuerst.** Die Signalkabel führen keinen Strom. Der ESP32-CAM braucht
5 V an seinem Pin `5V` – entweder:

- **über den USB-Adapter** (empfohlen): Adapter per USB an ein Netzteil
  (≥ 1 A) oder den Rechner, und zwei Kabel:

| Nr. | Von | Nach |
|---|---|---|
| 60 | Adapter-Buchse `5V` | ESP32-CAM `5V` |
| 61 | Adapter-Buchse `GND` | untere blaue Schiene |

- **oder über die 5-V-Schiene** (dann ohne Kabel 61) – reicht in der Regel
  nicht, siehe unten:

| Nr. | Von | Nach |
|---|---|---|
| 60 | ESP32-CAM `5V` (**nicht** `3V3`, **nicht** `VCC`) | obere rote Schiene (5 V) |

Die Schienen-Variante hat **im Test nicht funktioniert**: Die Kamera kam zwar
ins WLAN, das Dashboard lief aber nicht – über den Adapter sofort. Die Schiene
hängt am `VIN` des NodeMCU, hinter einer Diode, und alles teilt sich einen
USB-Port mit höchstens 500 mA. Fürs Verbinden mit dem WLAN reicht das gerade;
sobald Bilder gesendet werden, zieht der ESP32-CAM kurz bis 500 mA allein, die
Spannung bricht ein, und er startet neu. Also den Adapter nehmen. Nie beide
Wege gleichzeitig.

> **Die Buchsen am Adapter sind spiegelverkehrt** zur beschrifteten Rückseite
> der Kamera. Deshalb: Kamera aufstecken, auf dem Adapter die Ecke mit dem
> 5V-Pin markieren, Kamera abziehen. Die Buchse an der Markierung ist 5V, die
> daneben GND. Gegenprobe: Adapter an USB, zwischen den beiden Buchsen müssen
> ca. 5 V anliegen.

Dazu kommen fünf Signalverbindungen.

Klingelknopf:

| Nr. | Von | Nach |
|---|---|---|
| 55 | Taster, Bein 1 | ESP32-CAM `GPIO15` |
| 56 | Taster, Bein 2 (diagonal) | untere blaue Schiene |

Verbindung zum Hauptknoten – **gekreuzt**, TX geht auf RX:

| Nr. | Von | Nach |
|---|---|---|
| 57 | ESP8266 `D4` | ESP32-CAM `GPIO13` |
| 58 | ESP8266 `D3` | ESP32-CAM `GPIO14` |
| 59 | ESP32-CAM `GND` (**der neben 5V**) | untere blaue Schiene |

Kabel 59 ist die gemeinsame Masse. Ohne sie funktioniert die serielle
Verbindung nicht, auch wenn beide Boards für sich laufen.

**Seriellen Monitor der Kamera sehen:** zusätzlich Adapter-Buchse `U0R` an
Pin `U0R` und `U0T` an `U0T` – nicht kreuzen, das tut der Adapter schon. Dann
COM-Port des Adapters wählen, 115200 Baud, RST an der Kamera drücken.

> **D3 ist am NodeMCU gleichzeitig die FLASH-Taste.** Wenn ein Upload nicht
> anlaufen will, zieh Kabel 58 kurz ab.
>
> **D3 und D4 müssen beim Start des NodeMCU HIGH sein**, sonst startet er
> nicht. Ist der ESP32-CAM ohne Strom, während Kabel 57 und 58 stecken, kann
> er beide Leitungen nach unten ziehen, und der Hauptknoten bleibt beim Start
> hängen. Dann Kamera mit Strom versorgen oder Kabel 57 und 58 abziehen und
> Reset drücken.

Beide Boards arbeiten mit 3,3 V, ein Pegelwandler ist nicht nötig.

---

## Kabelbedarf

| Art | Anzahl |
|---|---|
| Male-Male (Brett zu Brett) | etwa 20 |
| Female-Male (Modul zu Brett) | etwa 33 |
| Widerstände | 8 |

Die Nummern 1 bis 61 umfassen 8 Widerstände. Mit Strom über den Adapter
sind es zusammen **53 Kabel**, über die 5-V-Schiene 52 (ohne Kabel 61).
Ein 40er-Set von jeder Sorte reicht.

---

## Reihenfolge zum Abhaken

1. Stromschienen, Kabel 1–5
2. Gelbe Kappe bei Expander #2 abziehen
3. Expander #1, Kabel 6–9
4. Expander #2, Kabel 10–13
5. **I2C testen** (Hauptknoten-Sketch, Startausgabe) – zwei verschiedene
   Adressen müssen erscheinen
6. Adressen in den Sketch eintragen
7. Tastenfeld, Kabel 14–21
8. Buzzer und Taster, Kabel 22–26
9. **Bedienung testen** – Piep pro Taste, `1234#` bestätigt
10. Spannungsteiler, Kabel 27–38
11. Sensoren, Kabel 39–54
12. **Alarm testen** – Grundlinie stimmt, Hand im Durchgang löst aus
13. Kameraknoten, Kabel 55–61 (GND neben 5V!)
14. **Dashboard testen** – und dann den ESP32-CAM abziehen, die Anlage muss
    weiterlaufen

Nach jedem Test-Schritt weißt du, welcher Abschnitt schuld ist, wenn etwas
klemmt. Spring keinen davon über.
