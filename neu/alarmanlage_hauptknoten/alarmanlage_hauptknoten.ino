/* ===========================================================================
   ALARMANLAGE - HAUPTKNOTEN
   Lernfeld 7, Cyber-Physische Systeme
   ---------------------------------------------------------------------------
   Board:        NodeMCU 1.0 (ESP-12E Module), ESP8266 mit 80 MHz
   Bibliotheken: Keypad     (Mark Stanley, Alexander Brevig)
                 Keypad_I2C (Joe Young)
                 ESP8266WiFi, Wire, SoftwareSerial, EEPROM (im Boardpaket
                 esp8266 enthalten)
   ---------------------------------------------------------------------------

   AUFGABE DES KNOTENS

   Dieser Knoten bildet die vollstaendige Wirkkette eines cyber-physischen
   Systems ab:

       SENSORIK              VERARBEITUNG             AKTORIK
       -------------------   ----------------------   ----------------------
       4x HC-SR04            ESP8266                  Buzzer (Signalton)
       4x4-Tastenfeld        Zustandsautomat          Meldung an den
       Innentaster           Plausibilisierung        Kameraknoten
       Befehle der Kamera    Einstellungen im Flash

   Die physikalische Groesse "Abstand" wird gemessen, im Mikrocontroller zu
   der logischen Aussage "Durchgang belegt" verdichtet und loest ueber den
   Aktor eine Reaktion in der physischen Welt aus. Genau dieser geschlossene
   Kreis aus Messen, Entscheiden und Handeln ist das Kennzeichen eines
   cyber-physischen Systems.

   Die gesamte Alarmlogik liegt bewusst hier und nicht im Kameraknoten.
   Faellt das WLAN, der Router oder der ESP32-CAM aus, ueberwacht und
   alarmiert die Anlage unveraendert weiter. Der Kameraknoten ist reiner
   Komfort, keine Voraussetzung. Fachbegriff: Die sicherheitsrelevante
   Funktion haengt nicht von einer unzuverlaessigen Komponente ab.

   ---------------------------------------------------------------------------
   ZUSTANDSAUTOMAT (endlicher Automat, finite state machine)

       Zustand   Bedeutung                         Aktor
       --------  --------------------------------  ----------------------
       SCHARF    Durchgang wird ueberwacht         still
       FREI      Durchgang ist freigegeben         leises Ticken
       ALARM     unerlaubter Durchgang, Sabotage   schnelles Piepen

       von      nach     Ausloeser
       -------  -------  ------------------------------------------------
       SCHARF   ALARM    Durchgang belegt, oder ein Sensor liefert 3 s
                         lang kein Echo (abgedeckt, abgesteckt)
       SCHARF   FREI     Freigabe: richtige PIN, Innentaster, Dashboard
       FREI     FREI     erneute Freigabe - die Freigabezeit beginnt neu
       FREI     SCHARF   nach der Mindestdauer, sobald der Durchgang 2 s
                         am Stueck leer ist - spaetestens nach der
                         Hoechstdauer
       ALARM    SCHARF   Freigabe (schaltet NUR den Alarm aus) oder
                         Alarmdauer abgelaufen

   Startwerte: Mindestdauer 5 s, Hoechstdauer 20 s, Alarmdauer 15 s. Im
   Dashboard geaenderte Werte und die PIN stehen im Flash und ueberleben
   einen Neustart. Innentaster beim Einschalten gedrueckt halten setzt
   alles auf die Startwerte zurueck - der Weg, wenn die PIN vergessen ist.

   Warum "Alarm aus" nicht gleich freigibt: Steht noch jemand im Durchgang,
   wuerde FREI nach Ablauf sofort wieder scharf schalten und erneut
   ausloesen. Deshalb erst Alarm aus, dann - nachdem der Durchgang 2 s frei
   war - wieder normale Ueberwachung. Die naechste Freigabe gibt frei.

   ---------------------------------------------------------------------------
   VERKABELUNG

       Signal                          NodeMCU   GPIO
       ------------------------------  --------  ----
       SDA (beide Portexpander)        D1          5
       SCL (beide Portexpander)        D2          4
       TRIG (alle vier Sensoren)       D8         15
       ECHO Sensor 1 (ueber Teiler)    D5         14
       ECHO Sensor 2 (ueber Teiler)    D6         12
       ECHO Sensor 3 (ueber Teiler)    D7         13
       ECHO Sensor 4 (ueber Teiler)    D0         16
       Link RX (vom ESP32-CAM GPIO14)  D3          0
       Link TX (zum ESP32-CAM GPIO13)  D4          2
       Buzzer S (aktiver Buzzer)       RX          3
       Buzzer + / -                    3V3 / GND

       PCF8574 #1 (0x20)   P0..P3 Zeilen, P4..P7 Spalten des Tastenfelds
       PCF8574 #2 (0x21)   P1 Innentaster gegen GND, P0 frei (Pruefbit)

   STRAPPING-PINS: Der ESP8266 liest beim Einschalten GPIO0 (D3), GPIO2 (D4)
   und GPIO15 (D8), um zu entscheiden, ob er das Programm startet oder auf
   einen Upload wartet. D3 und D4 muessen dabei HIGH, D8 LOW sein. TRIG an
   D8 ist unkritisch, weil der Sensor-Eingang den Pin nicht hochzieht. Ein
   stromloser ESP32-CAM an D3/D4 kann die Leitungen dagegen auf LOW ziehen,
   dann startet der Hauptknoten nicht - Kamera deshalb zuerst einschalten.

   PEGELANPASSUNG, zwingend erforderlich
   Der HC-SR04 arbeitet mit 5 V und gibt am Echo-Ausgang 5 V ab. Die GPIOs
   des ESP8266 sind nur bis 3,3 V spezifiziert. Jede Echo-Leitung laeuft
   deshalb ueber einen Spannungsteiler aus zwei Widerstaenden:

       ECHO o--[ R1 = 1 kOhm ]--+--o GPIO
                                |
                          [ R2 = 2 kOhm ]
                                |
                               GND

       U_aus = U_ein * R2 / (R1 + R2) = 5 V * 2000 / 3000 = 3,33 V

   Der GPIO-Eingang ist hochohmig und belastet den Teiler praktisch nicht,
   die Rechnung gilt also unveraendert. Der Trigger-Ausgang braucht keinen
   Teiler: dort sendet der 3,3-V-Mikrocontroller an den 5-V-Sensor, und
   3,3 V liegen ueber der Umschaltschwelle des HC-SR04.

   ---------------------------------------------------------------------------
   BEDIENUNG AM TASTENFELD

       Ziffern, dann #   -> PIN pruefen
       *                 -> Eingabe loeschen
       5 s ohne Taste    -> angefangene Eingabe verfaellt
       5x falsche PIN    -> Tastenfeld 60 s gesperrt

   ---------------------------------------------------------------------------
   PROTOKOLL ZUM KAMERAKNOTEN

   Asynchron seriell, 9600 Baud, 8N1, zeilenweise im Klartext. Bewusst
   einfach gehalten, damit es mit einem Terminalprogramm mitlesbar und
   damit pruefbar ist.

       Richtung         Nachricht              Bedeutung
       ---------------  ---------------------  ------------------------------
       ESP8266 -> CAM   Z:0 / Z:1 / Z:2        Zustand SCHARF/FREI/ALARM, alle
                                               2 s und bei jeder Aenderung
                        E:min,max,alarm        geltende Zeiten in Sekunden
                        PIN:OK / PIN:FEHLER    Antwort auf PIN:xxxx
       CAM -> ESP8266   FREI                   Freigabe aus dem Dashboard
                        KLINGEL                Klingelknopf gedrueckt
                        IP:x.x.x.x             Adresse des Dashboards
                        EINST?                 bitte Zeiten melden
                        ZEITEN:min,max,alarm   neue Zeiten (Antwort E:...)
                        PIN:xxxx               neue PIN, 4-8 aus 0-9, A-D

   Das zyklische Lebenszeichen Z:x erlaubt dem Kameraknoten zu erkennen, ob
   die Alarmanlage ueberhaupt noch antwortet. Bleibt es aus, zeigt das
   Dashboard "Keine Verbindung" statt eines veralteten Zustands.

   Die PIN kennt nur dieser Knoten. Das Dashboard kann sie setzen, aber nie
   auslesen - es gibt schlicht keine Nachricht dafuer.

   ---------------------------------------------------------------------------
   HINWEISE

   Buzzer: Vorausgesetzt ist ein AKTIVER Buzzer mit S/+/- (z. B. KY-012),
   S = HIGH -> Ton an. Fuer einen passiven Buzzer PASSIV_HZ setzen.

   Flashen: Den Buzzer-Draht an RX und den Link-Draht an D3 vor jedem Upload
   abstecken. Beide Pins benutzt der Programmer, sonst bricht der Upload ab.

   Vor der Abgabe: Im Konfigurationsblock steht die Start-PIN im Klartext.
   Gegebenenfalls durch einen Platzhalter ersetzen.
   =========================================================================== */

#include <ESP8266WiFi.h>
#include <Wire.h>
#include <Keypad_I2C.h>
#include <Keypad.h>
#include <SoftwareSerial.h>
#include <EEPROM.h>

/* ---------------------------------------------------------------------------
   KONFIGURATION
   Alle Werte, die man im Betrieb anpassen moechte, stehen an einer Stelle.
   PIN und Zeiten sind nur Startwerte - im Dashboard geaenderte Werte stehen
   im Flash und gelten dann stattdessen.
   --------------------------------------------------------------------------- */

const char     PIN_START[]    = "1234";   // Zugangscode, 4-8 Zeichen aus 0-9 und A-D
const uint16_t FREIGABE_S     = 5;        // FREI haelt MINDESTENS so lange, egal was die Sensoren sehen
const uint16_t FREIGABE_MAX_S = 20;       // spaetestens danach scharf, auch wenn noch belegt
const uint16_t ALARM_S        = 15;       // so lange laeuft ein Alarm ohne Freigabe

/* Erkennung.
   SCHWELLE_CM: Erkannt wird nicht ein absoluter Abstand, sondern die
   Abweichung von der beim Start gemessenen Grundlinie. 15 cm liegen sicher
   ueber der Messunsicherheit durch Temperaturschwankungen (siehe Abschnitt
   SENSORIK).
   TREFFER_NOETIG: Plausibilisierung. Ein einzelner Messwert kann durch ein
   Streuecho oder eine Reflexion an einer Kante falsch sein. "Belegt" gilt
   ein Sensor deshalb erst, wenn mehrere Messungen in Folge naeher als die
   Grundlinie sind - dasselbe Prinzip wie das Entprellen eines Tasters, nur
   auf einen Messwert angewandt. Bei 60 ms Messtakt loest der Alarm damit
   spaetestens 120 ms nach dem Betreten der Messlinie aus.
   STOERUNG_MS: Sabotageerkennung. Liefert ein Sensor so lange gar kein
   Echo, ist er abgedeckt oder abgesteckt.                                  */
const int           SCHWELLE_CM    = 15;
const uint8_t       TREFFER_NOETIG = 2;
const unsigned long STOERUNG_MS    = 3000;

// Zeiten
const unsigned long FREI_RUHE_MS       = 2000;   // nach der Mindestdauer scharf, sobald der Durchgang so lange leer ist
const unsigned long EINGABE_TIMEOUT_MS = 5000;   // angefangene PIN verfaellt
const uint8_t       MAX_FEHLVERSUCHE   = 5;      // dann Tastensperre
const unsigned long SPERRE_MS          = 60000;  // Dauer der Tastensperre

// Klaenge
const uint16_t      KLINGEL_DING_HZ    = 659;    // Ding-Dong: hoher Ton (e''), 0 = ohne Tonhoehe
const uint16_t      KLINGEL_DONG_HZ    = 523;    // Ding-Dong: tiefer Ton (c''), 0 = ohne Tonhoehe
const unsigned long FREI_TICK_MS       = 30;     // Freizeichen: Dauer eines Ticks, 0 = Freizeichen aus
const unsigned long FREI_TICK_PAUSE_MS = 1000;   // Freizeichen: Pause zwischen zwei Ticks
const int           BUZZER_LEISE_PWM   = 80;     // Lautstaerke des Ticks, 1-1023 (kleiner = leiser)
const uint16_t      PASSIV_HZ          = 0;      // 0 = aktiver Buzzer; bei passivem Buzzer Tonhoehe, z. B. 2000

/* Messtakt. Ein HC-SR04 braucht nach jeder Messung etwa 60 ms, bis sein
   eigener Nachhall abgeklungen ist - sonst misst er beim naechsten Ping
   das Echo des vorigen. Alle vier Sensoren werden gleichzeitig ausgeloest
   und gemessen, also gilt der Takt fuer alle zusammen.                     */
const unsigned long MESS_INTERVALL_MS = 60;

/* Maximale Wartezeit auf ein Echo.
       Reichweite = Schallgeschwindigkeit * Zeit / 2
       4,3 m      = 343 m/s * 25 ms / 2
   Die Messung endet frueher, sobald alle Sensoren geantwortet haben - bei
   einem Tuerrahmen von 80 cm nach rund 5 ms. Die volle Wartezeit faellt
   nur an, wenn ein Sensor gar nicht antwortet. Sensoren, die schon beim
   Start kein Echo hatten, werden deshalb gar nicht erst abgewartet.        */
const unsigned long ECHO_TIMEOUT_US = 25000;

const unsigned long ZUSTAND_INTERVALL_MS = 2000;  // Lebenszeichen an die Kamera
const unsigned long IO_INTERVALL_MS      = 20;    // so oft wird der Innentaster abgefragt

/* I2C-Adressen der beiden Portexpander.
   Der PCF8574 belegt den Adressbereich 0x20 bis 0x27. Die drei Adresspins
   A0 bis A2 waehlen die unteren drei Bits. Expander 1 hat alle drei Kappen
   auf der Masseseite (0x20), bei Expander 2 sitzt die A0-Kappe auf der
   Plusseite, das setzt Bit 0 und ergibt 0x21.                               */
const uint8_t ADR_KEYPAD = 0x20;   // Matrixtastatur
const uint8_t ADR_IO     = 0x21;   // Innentaster

/* ---------------------------------------------------------------------------
   PINBELEGUNG
   --------------------------------------------------------------------------- */

const uint8_t PIN_SDA     = 5;    // D1
const uint8_t PIN_SCL     = 4;    // D2
const uint8_t PIN_TRIG    = 15;   // D8, gemeinsam fuer alle vier Sensoren
const uint8_t PIN_ECHO[4] = { 14, 12, 13, 16 };   // D5, D6, D7, D0
const uint8_t PIN_LINK_RX = 0;    // D3, vom ESP32-CAM
const uint8_t PIN_LINK_TX = 2;    // D4, zum ESP32-CAM
const uint8_t PIN_BUZZER  = 3;    // RX, S-Pin des Buzzers

/* Pins am zweiten Portexpander.
   P0 bleibt unbeschaltet und dient als Pruefbit: Ein offener Eingang des
   PCF8574 liest immer HIGH (siehe ioLesen()). Kommt er als LOW an, war die
   Abfrage gestoert, und der Wert wird verworfen - so kann ein Busfehler
   nicht als "Taster gedrueckt" missverstanden werden und freigeben.        */
const uint8_t P_PRUEF  = 0;
const uint8_t P_TASTER = 1;

/* Der ESP8266 hat nur eine vollwertige UART, und die ist fuer den seriellen
   Monitor belegt. Die Verbindung zum Kameraknoten laeuft deshalb ueber eine
   in Software nachgebildete Schnittstelle. 9600 Baud sind bewusst niedrig:
   Softwareschnittstellen erzeugen die Bitzeiten durch Abzaehlen von
   Prozessortakten und werden bei hohen Baudraten unzuverlaessig, sobald
   anderer Code (etwa eine Interrupt-Routine) dazwischenfunkt.              */
SoftwareSerial camLink;

/* ---------------------------------------------------------------------------
   MATRIXTASTATUR

   Ein 4x4-Tastenfeld hat 16 Tasten, aber nur 8 Anschluesse. Die Tasten
   sitzen an den Kreuzungspunkten von vier Zeilen und vier Spalten. Die
   Bibliothek legt reihum eine Zeile auf LOW und liest die vier Spalten; die
   Spalte, die dabei auf LOW geht, bestimmt zusammen mit der Zeile die
   gedrueckte Taste (Matrix-Scan). Das spart Anschluesse, kostet aber immer
   noch acht - mehr, als der NodeMCU neben Sensoren und Link frei hat.
   Deshalb sitzt das Tastenfeld an einem Portexpander: Der I2C-Bus braucht
   nur zwei Leitungen fuer beliebig viele Teilnehmer.
   --------------------------------------------------------------------------- */

const byte ZEILEN  = 4;
const byte SPALTEN = 4;

char tasten[ZEILEN][SPALTEN] = {
  { '1', '2', '3', 'A' },
  { '4', '5', '6', 'B' },
  { '7', '8', '9', 'C' },
  { '*', '0', '#', 'D' }
};

// Nummern der Expander-Pins, nicht der GPIOs des ESP
byte zeilenPins[ZEILEN]   = { 0, 1, 2, 3 };   // P0..P3
byte spaltenPins[SPALTEN] = { 4, 5, 6, 7 };   // P4..P7

Keypad_I2C keypad(makeKeymap(tasten), zeilenPins, spaltenPins,
                  ZEILEN, SPALTEN, ADR_KEYPAD, PCF8574);

/* ---------------------------------------------------------------------------
   ZUSTANDSVARIABLEN

   Alle eigenen Datentypen stehen hier vor der ersten Funktion. Die
   Arduino-IDE erzeugt fuer jede Funktion automatisch einen Prototyp und
   setzt ihn vor die erste Funktion - dort muessen die Typen schon bekannt
   sein, sonst bricht das Kompilieren ab.
   --------------------------------------------------------------------------- */

enum Zustand { SCHARF, FREI, ALARM };
Zustand zustand = SCHARF;

unsigned long zustandSeit    = 0;
unsigned long letzteBelegung = 0;      // wann der Durchgang zuletzt belegt war
bool          wartenBisFrei  = false;  // nach "Alarm aus": erst wieder ausloesen, wenn der Durchgang frei war

/* Einstellungen, die das Dashboard aendern kann. Sie gelten sofort und
   stehen zusaetzlich im Flash, damit sie einen Neustart ueberleben.

   Der ESP8266 hat kein echtes EEPROM. Die Bibliothek bildet es in einem
   Sektor des Flash-Speichers nach: Sie haelt eine Kopie im RAM und schreibt
   sie erst bei commit() zurueck. Ein Flash-Sektor vertraegt nur etwa
   10 000 bis 100 000 Loeschzyklen - geschrieben wird deshalb nur, wenn sich
   wirklich etwas aendert, nie im laufenden Betrieb.

   Die Kennung erkennt, ob im Flash schon gueltige Daten stehen: Ein neuer
   Chip enthaelt dort 0xFF-Bytes, ein anderer Sketch vielleicht beliebige
   Werte. Passt die Kennung nicht, gelten die Startwerte.                   */
char     pin[9];                      // 8 Zeichen plus Nullterminator
uint16_t freigabeS;
uint16_t freigabeMaxS;
uint16_t alarmS;

struct Gespeichert {
  uint32_t kennung;
  char     pin[9];
  uint16_t freigabeS;
  uint16_t freigabeMaxS;
  uint16_t alarmS;
};
const uint32_t KENNUNG = 0xA1A2A301;

// Sensoren
int           grundlinie[4];                                         // Ruheabstand je Sensor in cm
uint8_t       treffer[4]          = { 0, 0, 0, 0 };                  // Messungen in Folge naeher als die Grundlinie
bool          belegt[4]           = { false, false, false, false };
bool          vorhanden[4]        = { false, false, false, false };  // hatte beim Start ein Echo
unsigned long letztesEcho[4]      = { 0, 0, 0, 0 };
bool          stoerung[4]         = { false, false, false, false };  // seit STOERUNG_MS kein Echo
bool          stoerungGemeldet[4] = { false, false, false, false };  // Alarm dafuer schon ausgeloest
unsigned long letzteMessung       = 0;

// Tastenfeld
char          eingabe[9];             // PIN-Puffer, 8 Zeichen plus Null
uint8_t       eingabeLaenge = 0;
unsigned long letzteTaste   = 0;
uint8_t       fehlversuche  = 0;
bool          gesperrt      = false;
unsigned long gesperrtSeit  = 0;

// Innentaster: Abfragen in Folge mit gedruecktem Taster
uint8_t tasterGedrueckt = 0;

/* Eingangspuffer fuer die Zeilen vom Kameraknoten.
   Bewusst ein festes Zeichenfeld und kein String-Objekt: Strings fordern bei
   jedem Anhaengen neuen Speicher an und geben den alten frei. Auf einem
   ESP8266 mit rund 40 kB Heap zerstueckelt das im Dauerbetrieb den Speicher
   (Heap-Fragmentierung), bis irgendwann eine Anforderung fehlschlaegt,
   obwohl in Summe noch genug frei waere. Ein festes Feld kann das nicht.   */
char    linkPuffer[41];
uint8_t linkLaenge      = 0;
char    dashboardIp[16] = "";

/* Buzzer. buzzerJetzt merkt sich, was gerade am Pin anliegt: still, voll,
   leise oder eine Frequenz in Hz (ab 100). So wird nur bei einer Aenderung
   geschaltet und nicht in jedem Schleifendurchlauf.                        */
const uint16_t BUZZER_STILL = 0;
const uint16_t BUZZER_VOLL  = 1;
const uint16_t BUZZER_LEISE = 2;   // per PWM abgeschwaecht

uint16_t      buzzerJetzt   = BUZZER_STILL;
unsigned long buzzerWechsel = 0;   // fuer piepMuster()

/* Tonfolgen werden nicht mit delay() abgespielt, sondern als kleine
   Ablaufsteuerung: melodieBedienen() prueft bei jedem Schleifendurchlauf,
   ob der naechste Schritt faellig ist. Waehrend ein Bestaetigungston
   laeuft, messen die Sensoren also weiter und das Tastenfeld bleibt
   bedienbar.                                                               */
struct TonSchritt { uint16_t art; uint16_t anMs; uint16_t ausMs; };

TonSchritt    melodie[4];
uint8_t       melodieLaenge  = 0;
uint8_t       melodieIndex   = 0;
bool          melodieLaeuft  = false;
bool          melodiePhaseAn = false;
unsigned long melodieWechsel = 0;

/* ---------------------------------------------------------------------------
   I2C-BUS UND PORTEXPANDER
   --------------------------------------------------------------------------- */

/* Prueft, ob ein Teilnehmer auf eine Adresse antwortet.
   Dazu wird ein leeres Telegramm adressiert und abgeschickt. Rueckgabe 0
   bedeutet: Ein Baustein hat das Bestaetigungsbit (ACK) gesetzt.           */
bool i2cGeraetDa(uint8_t adr) {
  Wire.beginTransmission(adr);
  return Wire.endTransmission() == 0;
}

/* Startet den Bus und gibt eine verstaendliche Diagnose aus.
   Vertauschte Datenleitungen sind der haeufigste Verdrahtungsfehler am I2C,
   deshalb wird im Fehlerfall einmal mit getauschtem SDA und SCL geprueft.
   Findet sich dann ein Teilnehmer, laeuft die Anlage trotzdem weiter und
   meldet den Verdacht im seriellen Monitor.                                */
void i2cStarten() {
  Wire.begin(PIN_SDA, PIN_SCL);
  Wire.setClock(100000);            // Standard Mode, 100 kHz - robust bei langen Kabeln

  if (!i2cGeraetDa(ADR_KEYPAD) && !i2cGeraetDa(ADR_IO)) {
    Wire.begin(PIN_SCL, PIN_SDA);
    Wire.setClock(100000);
    if (i2cGeraetDa(ADR_KEYPAD) || i2cGeraetDa(ADR_IO)) {
      Serial.println(F("Hinweis: SDA und SCL sind vertauscht gesteckt - laeuft trotzdem."));
    } else {
      Wire.begin(PIN_SDA, PIN_SCL);
      Wire.setClock(100000);
    }
  }

  // Bus abtasten und alle gefundenen Adressen ausgeben
  Serial.print(F("Gefundene I2C-Geraete:"));
  uint8_t anzahl = 0;
  for (uint8_t adr = 0x08; adr < 0x78; adr++) {   // 0x00-0x07 und 0x78-0x7F sind reserviert
    if (i2cGeraetDa(adr)) {
      Serial.printf(" 0x%02X", adr);
      anzahl++;
    }
  }
  if (anzahl == 0) Serial.print(F(" keine"));
  Serial.println();

  bool keypadDa = i2cGeraetDa(ADR_KEYPAD);
  bool ioDa     = i2cGeraetDa(ADR_IO);
  Serial.printf("Expander Tastenfeld (0x%02X): %s\n", ADR_KEYPAD, keypadDa ? "ok" : "FEHLT");
  Serial.printf("Expander Taster     (0x%02X): %s\n", ADR_IO, ioDa ? "ok" : "FEHLT");

  if (keypadDa && ioDa) return;

  if (anzahl == 0) {
    Serial.println(F("  -> Kein Expander antwortet: VCC (3V3), GND, SDA (D1) und SCL (D2) pruefen."));
  } else if (keypadDa && anzahl == 1) {
    Serial.println(F("  -> Vermutlich haben beide Expander dieselbe Adresse."));
    Serial.println(F("     Beim zweiten die A0-Kappe von der '-'-Seite auf die '+'-Seite umsetzen."));
  } else {
    Serial.println(F("  -> Die Expander antworten unter anderen Adressen als eingestellt."));
    Serial.println(F("     Die oben gefundenen Werte bei ADR_KEYPAD und ADR_IO eintragen."));
  }
}

/* Schreibt ein Byte auf den zweiten Expander.
   Der PCF8574 kennt keine einzeln adressierbaren Pins und keine
   Richtungsregister: Man schreibt immer alle acht Bits auf einmal. Eine 1
   schaltet einen schwachen Pull-up nach VCC ein - so wird der Pin zum
   Eingang, den ein Taster nach Masse ziehen kann (quasi-bidirektionaler
   Port). Eine 0 zieht den Pin kraeftig auf Masse. Fuer reine Eingaenge
   schreibt man deshalb 0xFF.                                               */
void ioSchreiben(uint8_t wert) {
  Wire.beginTransmission(ADR_IO);
  Wire.write(wert);
  Wire.endTransmission();
}

// Liest alle acht Pins des Expanders als ein Byte
uint8_t ioLesen() {
  Wire.requestFrom(ADR_IO, (uint8_t)1);
  if (Wire.available()) return Wire.read();
  return 0xFF;                       // kein Teilnehmer: alles als HIGH = nicht gedrueckt werten
}

/* ---------------------------------------------------------------------------
   AKTORIK: BUZZER

   Ein AKTIVER Buzzer hat einen eigenen Oszillator: Gleichspannung an S
   genuegt, und er piept mit seiner festen Eigenfrequenz. Ein PASSIVER
   Buzzer ist nur ein Lautsprecher und braucht eine Wechselspannung in der
   gewuenschten Tonhoehe - die erzeugt tone() per Timer-Interrupt als
   Rechtecksignal.

   Leise wird der aktive Buzzer ueber Pulsweitenmodulation (PWM):
   analogWrite() schaltet den Pin mit rund 1 kHz an und aus. Bei einem
   Tastverhaeltnis von 80/1023 liegt im Mittel nur knapp ein Zehntel der
   Spannung an - der Ton wird leiser und etwas rauer.
   --------------------------------------------------------------------------- */

// Schaltet nur bei einer Aenderung
void buzzer(uint16_t art) {
  if (art == buzzerJetzt) return;
  // digitalWrite() beendet auch PWM und tone() - so ist der alte Klang sicher aus
  digitalWrite(PIN_BUZZER, LOW);
  if (art == BUZZER_VOLL) {
    if (PASSIV_HZ) tone(PIN_BUZZER, PASSIV_HZ);
    else           digitalWrite(PIN_BUZZER, HIGH);
  } else if (art == BUZZER_LEISE) {
    analogWrite(PIN_BUZZER, BUZZER_LEISE_PWM);
  } else if (art != BUZZER_STILL) {
    tone(PIN_BUZZER, art);           // Frequenz in Hz, z. B. fuers Ding-Dong
  }
  buzzerJetzt = art;
}

// Dauerndes Muster fuer FREI (leises Ticken) und ALARM (schnelles Piepen), ohne delay()
void piepMuster(uint16_t art, unsigned long anMs, unsigned long ausMs) {
  unsigned long jetzt = millis();
  bool an = (buzzerJetzt != BUZZER_STILL);
  if (an && jetzt - buzzerWechsel >= anMs) {
    buzzer(BUZZER_STILL);
    buzzerWechsel = jetzt;
  } else if (!an && jetzt - buzzerWechsel >= ausMs) {
    buzzer(art);
    buzzerWechsel = jetzt;
  }
}

void melodieStarten(const TonSchritt *schritte, uint8_t anzahl) {
  if (anzahl > 4) anzahl = 4;
  for (uint8_t i = 0; i < anzahl; i++) melodie[i] = schritte[i];
  melodieLaenge  = anzahl;
  melodieIndex   = 0;
  melodieLaeuft  = true;
  melodiePhaseAn = true;
  melodieWechsel = millis();
  buzzer(melodie[0].art);
}

// Spielt die laufende Tonfolge Schritt fuer Schritt ab, ohne zu warten
void melodieBedienen() {
  if (!melodieLaeuft) return;
  unsigned long jetzt = millis();
  const TonSchritt &s = melodie[melodieIndex];

  if (melodiePhaseAn && jetzt - melodieWechsel >= s.anMs) {
    buzzer(BUZZER_STILL);
    melodiePhaseAn = false;
    melodieWechsel = jetzt;
  } else if (!melodiePhaseAn && jetzt - melodieWechsel >= s.ausMs) {
    melodieIndex++;
    if (melodieIndex >= melodieLaenge) {
      melodieLaeuft = false;
      buzzerWechsel = jetzt;
      return;
    }
    buzzer(melodie[melodieIndex].art);
    melodiePhaseAn = true;
    melodieWechsel = jetzt;
  }
}

// Die Signale der Anlage, akustisch klar unterscheidbar
void tonTastendruck() { static const TonSchritt m[] = { { BUZZER_VOLL, 40, 0 } };                                                    melodieStarten(m, 1); }
void tonOk()          { static const TonSchritt m[] = { { BUZZER_VOLL, 80, 60 }, { BUZZER_VOLL, 80, 60 }, { BUZZER_VOLL, 200, 0 } }; melodieStarten(m, 3); }
void tonFehler()      { static const TonSchritt m[] = { { BUZZER_VOLL, 300, 120 }, { BUZZER_VOLL, 300, 0 } };                     melodieStarten(m, 2); }
void tonAlarmAus()    { static const TonSchritt m[] = { { BUZZER_VOLL, 400, 0 } };                                                   melodieStarten(m, 1); }

// Ding-Dong: hoher kurzer Ton, dann tiefer langer
void tonKlingel() {
  const TonSchritt m[] = {
    { (uint16_t)(KLINGEL_DING_HZ ? KLINGEL_DING_HZ : BUZZER_VOLL), 350, 60 },
    { (uint16_t)(KLINGEL_DONG_HZ ? KLINGEL_DONG_HZ : BUZZER_VOLL), 700, 0 }
  };
  melodieStarten(m, 2);
}

/* ---------------------------------------------------------------------------
   SENSORIK: ULTRASCHALL-LAUFZEITMESSUNG

   Der HC-SR04 sendet nach einem Startimpuls acht Schwingungen mit 40 kHz
   und legt seinen Echo-Ausgang fuer die Dauer der Schalllaufzeit auf HIGH.
   Aus dieser Zeit folgt der Abstand:

       s = v * t / 2          v = Schallgeschwindigkeit, t = gemessene Zeit,
                              geteilt durch 2, weil der Schall hin und
                              zurueck laeuft

   Mit v = 343 m/s bei 20 Grad Celsius ergibt sich

       s[cm] = t[us] * 0,0343 / 2 = t[us] / 58,3

   Daher der Teiler 58 im Code.

   Messunsicherheit: Die Schallgeschwindigkeit haengt von der Temperatur ab,
   naeherungsweise v = (331,3 + 0,606 * T) m/s. Zwischen 0 und 30 Grad
   schwankt sie um rund 6 Prozent, bei 90 cm Messstrecke also um etwa 5 cm.
   Die Ausloeseschwelle von 15 cm liegt bewusst darueber. Eine Kompensation
   waere mit einem Temperatursensor moeglich und ist hier nicht umgesetzt.
   --------------------------------------------------------------------------- */

/* Misst alle vier Sensoren auf einmal. Ergebnis in cm, -1 = kein Echo.

   Der Trigger ist gemeinsam, ein Puls startet also alle vier Sensoren
   gleichzeitig. Deshalb werden auch alle vier Echos gleichzeitig
   ausgemessen: Statt pulseIn(), das nur einen Pin beobachten kann, laeuft
   eine Schleife, die alle vier Pins reihum abfragt (Polling) und je Sensor
   einen kleinen Zustandsautomaten fuehrt. Mit pulseIn() kaeme jeder Sensor
   nur bei jeder vierten Messung dran - wer zuegig durchgeht, waere schon
   wieder weg, bevor derselbe Sensor zweimal in Folge anschlaegt.

   Die Abfrage aller vier Pins dauert wenige Mikrosekunden. Der Fehler
   dadurch liegt unter einem Millimeter und ist bedeutungslos.

   nurVorhandene: Sensoren ohne Echo beim Start nicht abwarten, sonst
   dauerte jede Messung die volle ECHO_TIMEOUT_US.                          */
void alleMessen(int abstand[4], bool nurVorhandene) {
  // Je Sensor: 0 = alter Puls laeuft noch, warten auf LOW
  //            1 = warten auf Pulsbeginn
  //            2 = Puls laeuft
  //            3 = fertig
  uint8_t       phase[4];
  unsigned long beginn[4] = { 0, 0, 0, 0 };
  uint8_t       offen = 0;

  for (uint8_t i = 0; i < 4; i++) {
    abstand[i] = -1;
    if (nurVorhandene && !vorhanden[i]) {
      phase[i] = 3;                  // gar nicht erst abwarten
    } else {
      phase[i] = digitalRead(PIN_ECHO[i]) ? 0 : 1;
      offen++;
    }
  }
  if (offen == 0) return;

  digitalWrite(PIN_TRIG, LOW);
  delayMicroseconds(3);              // definierter Ruhepegel vor dem Impuls
  digitalWrite(PIN_TRIG, HIGH);
  delayMicroseconds(10);             // Startimpuls, Datenblatt fordert >= 10 us
  digitalWrite(PIN_TRIG, LOW);

  unsigned long start = micros();
  while (offen > 0 && micros() - start < ECHO_TIMEOUT_US) {
    unsigned long t = micros();
    for (uint8_t i = 0; i < 4; i++) {
      bool hoch = digitalRead(PIN_ECHO[i]);
      switch (phase[i]) {
        case 0:
          if (!hoch) phase[i] = 1;
          break;
        case 1:
          if (hoch) { beginn[i] = t; phase[i] = 2; }
          break;
        case 2:
          if (!hoch) {
            abstand[i] = (int)((t - beginn[i]) / 58);   // Mikrosekunden in Zentimeter
            phase[i] = 3;
            offen--;
          }
          break;
      }
    }
  }
}

/* Nimmt im Leerlauf den Ruheabstand jedes Sensors auf.
   Erkannt wird spaeter nicht ein absoluter Abstand, sondern die Abweichung
   davon. Dadurch passt sich die Anlage von selbst an die Breite des
   Tuerrahmens an und muss nicht eingemessen werden. Je Sensor werden zehn
   Werte gemittelt (arithmetisches Mittel), um Ausreisser zu daempfen.
   Ein Sensor, der dabei nie antwortet, gilt als nicht vorhanden und wird
   nicht ueberwacht - sonst gaebe es sofort Sabotagealarm.                 */
void grundlinieMessen() {
  Serial.println(F("Grundlinie wird gemessen - Durchgang bitte frei halten."));
  long summe[4]   = { 0, 0, 0, 0 };
  int  gueltig[4] = { 0, 0, 0, 0 };
  for (uint8_t n = 0; n < 10; n++) {
    int d[4];
    alleMessen(d, false);
    for (uint8_t i = 0; i < 4; i++) {
      if (d[i] > 2 && d[i] < 400) { summe[i] += d[i]; gueltig[i]++; }
    }
    delay(MESS_INTERVALL_MS);        // Nachhall abklingen lassen
  }
  for (uint8_t i = 0; i < 4; i++) {
    vorhanden[i]   = (gueltig[i] > 0);
    grundlinie[i]  = vorhanden[i] ? (int)(summe[i] / gueltig[i]) : 0;
    letztesEcho[i] = millis();
    if (vorhanden[i]) {
      Serial.printf("Sensor %d: Grundlinie %d cm (%d von 10 Messungen gueltig)\n",
                    i + 1, grundlinie[i], gueltig[i]);
    } else {
      Serial.printf("Sensor %d: KEIN ECHO - wird NICHT ueberwacht. 5 V, GND, Trig an D8 "
                    "und Echo ueber den Spannungsteiler pruefen, dann Reset\n", i + 1);
    }
  }
}

/* Misst alle Sensoren und wertet sie aus.
   Plausibilisierung (TREFFER_NOETIG): "belegt" erst nach mehreren
   Messungen in Folge naeher als die Grundlinie, "frei" schon nach einer.
   Das ist bewusst unsymmetrisch: Ein Fehlalarm durch ein Streuecho ist
   laestig, ein kurz zu frueh gemeldetes "frei" dagegen folgenlos.
   Sabotage: Bleibt das Echo STOERUNG_MS lang ganz aus, gilt der Sensor als
   gestoert.                                                               */
void sensorenMessen(unsigned long jetzt) {
  if (jetzt - letzteMessung < MESS_INTERVALL_MS) return;
  letzteMessung = jetzt;

  int d[4];
  alleMessen(d, true);
  for (uint8_t i = 0; i < 4; i++) {
    if (!vorhanden[i]) continue;     // hatte schon beim Start kein Echo

    bool echo = (d[i] > 2 && d[i] < 400);
    if (echo) {
      letztesEcho[i] = jetzt;
      if (stoerung[i]) {
        stoerung[i]         = false;
        stoerungGemeldet[i] = false;
        Serial.printf("Sensor %d: Echo wieder da\n", i + 1);
      }
    } else if (!stoerung[i] && jetzt - letztesEcho[i] >= STOERUNG_MS) {
      stoerung[i] = true;
      Serial.printf("Sensor %d: seit %lu s kein Echo - abgedeckt oder abgesteckt?\n",
                    i + 1, STOERUNG_MS / 1000);
    }

    bool naeher = (echo && d[i] < grundlinie[i] - SCHWELLE_CM);
    if (!naeher)               treffer[i] = 0;
    else if (treffer[i] < 255) treffer[i]++;   // Ueberlauf des 8-Bit-Zaehlers verhindern
    belegt[i] = (treffer[i] >= TREFFER_NOETIG);
  }
}

// Der Durchgang gilt als belegt, sobald ein beliebiger Sensor anspricht (ODER-Verknuepfung)
bool durchgangBelegt() {
  for (uint8_t i = 0; i < 4; i++) if (belegt[i]) return true;
  return false;
}

/* true, wenn ein Sensor gestoert ist, fuer den noch kein Alarm ausgeloest
   wurde. Diese Stoerungen gelten danach als gemeldet: pro Stoerung genau
   ein Alarm. Ein kaputter Sensor laesst die Anlage also nicht endlos
   heulen, wird aber auch nicht still uebergangen.                          */
bool neueStoerung() {
  bool neu = false;
  for (uint8_t i = 0; i < 4; i++) {
    if (stoerung[i] && !stoerungGemeldet[i]) {
      stoerungGemeldet[i] = true;
      neu = true;
    }
  }
  return neu;
}

/* ---------------------------------------------------------------------------
   EINSTELLUNGEN (PIN UND ZEITEN)
   --------------------------------------------------------------------------- */

// 4 bis 8 Zeichen, nur Tasten, die es am Tastenfeld gibt (ohne * und #)
bool pinGueltig(const char *p) {
  uint8_t n = 0;
  while (n < 9 && p[n]) {
    char c = p[n];
    if (!((c >= '0' && c <= '9') || (c >= 'A' && c <= 'D'))) return false;
    n++;
  }
  return n >= 4 && n <= 8;
}

/* Uebernimmt neue Zeiten in Sekunden und haelt sie in sinnvollen Grenzen.
   Eingaben von aussen - hier aus dem Dashboard - werden grundsaetzlich
   geprueft, auch wenn die Bedienseite schon Grenzen setzt: Die serielle
   Leitung oder ein manipulierter Browser koennten beliebige Werte liefern. */
void zeitenSetzen(unsigned int mind, unsigned int hoechst, unsigned int alarm) {
  if (mind < 1)   mind = 1;
  if (mind > 120) mind = 120;
  unsigned int untergrenze = (mind > 5) ? mind : 5;
  if (hoechst < untergrenze) hoechst = untergrenze;
  if (hoechst > 600)         hoechst = 600;
  if (alarm < 5)   alarm = 5;
  if (alarm > 600) alarm = 600;     // ein endloser Alarm waere weder zulaessig noch sinnvoll
  freigabeS    = mind;
  freigabeMaxS = hoechst;
  alarmS       = alarm;
}

void einstellungenStandard() {
  strcpy(pin, PIN_START);
  zeitenSetzen(FREIGABE_S, FREIGABE_MAX_S, ALARM_S);
}

void einstellungenSpeichern() {
  Gespeichert g;
  g.kennung = KENNUNG;
  memcpy(g.pin, pin, sizeof(g.pin));
  g.freigabeS    = freigabeS;
  g.freigabeMaxS = freigabeMaxS;
  g.alarmS       = alarmS;
  EEPROM.put(0, g);
  EEPROM.commit();                  // erst jetzt wird der Flash-Sektor beschrieben
}

void einstellungenLaden() {
  EEPROM.begin(sizeof(Gespeichert));
  Gespeichert g;
  EEPROM.get(0, g);
  if (g.kennung == KENNUNG && pinGueltig(g.pin)) {
    memcpy(pin, g.pin, sizeof(pin));
    pin[sizeof(pin) - 1] = '\0';
    zeitenSetzen(g.freigabeS, g.freigabeMaxS, g.alarmS);
    Serial.println(F("Einstellungen aus dem Flash geladen"));
  } else {
    einstellungenStandard();
    Serial.println(F("Noch keine Einstellungen gespeichert - Startwerte aus dem Sketch"));
  }
  Serial.printf("Freigabe %u-%u s, Alarm %u s\n", freigabeS, freigabeMaxS, alarmS);
}

void einstellungenSenden() {
  camLink.printf("E:%u,%u,%u\r\n", (unsigned)freigabeS, (unsigned)freigabeMaxS, (unsigned)alarmS);
}

/* ---------------------------------------------------------------------------
   ZUSTANDSAUTOMAT
   --------------------------------------------------------------------------- */

void zustandSenden() {
  camLink.printf("Z:%d\r\n", (int)zustand);
}

/* Wie lange der aktuelle Zustand schon anhaelt.
   Bewusst mit frischem millis() statt mit dem "jetzt" vom Anfang von
   loop(): Wechselt der Zustand erst mitten in loop() (PIN, Taster,
   Dashboard), liegt zustandSeit NACH diesem "jetzt". "jetzt - zustandSeit"
   liefe dann unter null, ergaebe als vorzeichenloser Wert eine riesige
   Zahl, und jede Frist gaelte sofort als abgelaufen.                       */
unsigned long imZustandSeit() {
  return millis() - zustandSeit;
}

/* Einziger Weg, den Zustand zu wechseln.
   Dass alle Uebergaenge durch diese Funktion laufen, verhindert vergessene
   Nebenwirkungen: Zeitstempel, Aktor und Meldung an die Kamera werden
   garantiert mitgefuehrt.                                                  */
void setzeZustand(Zustand neu) {
  if (zustand == neu) return;
  zustand        = neu;
  zustandSeit    = millis();
  letzteBelegung = zustandSeit;
  wartenBisFrei  = false;
  melodieLaeuft  = false;
  buzzer(BUZZER_STILL);
  buzzerWechsel  = millis();
  zustandSenden();                  // Aenderungen sofort melden, nicht erst beim naechsten Lebenszeichen

  switch (zustand) {
    case SCHARF: Serial.println(F(">> SCHARF")); break;
    case FREI:   Serial.println(F(">> FREI"));   break;
    case ALARM:  Serial.println(F(">> ALARM"));  break;
  }
}

// Freigabe per PIN, Innentaster oder Dashboard
void freigeben() {
  if (zustand == ALARM) {
    // Erst nur den Alarm ausschalten - die naechste Freigabe gibt frei.
    // Begruendung siehe Kopf, Abschnitt ZUSTANDSAUTOMAT.
    setzeZustand(SCHARF);
    wartenBisFrei = true;
    Serial.println(F("Alarm ausgeschaltet - erneute Freigabe gibt den Durchgang frei"));
    tonAlarmAus();
    return;
  }
  if (zustand == FREI) {
    zustandSeit    = millis();      // Freigabezeit beginnt von vorn
    letzteBelegung = zustandSeit;
    Serial.println(F(">> FREI (neu gestartet)"));
  } else {
    setzeZustand(FREI);
  }
  tonOk();
}

/* Die Uebergaenge des Automaten, einmal je Schleifendurchlauf.
   Zeiten im Zustand nur ueber imZustandSeit() messen, nie ueber ein
   "jetzt" vom Anfang von loop() - Begruendung siehe dort.                  */
void zustandBedienen() {
  bool belegtJetzt = durchgangBelegt();
  if (belegtJetzt) letzteBelegung = millis();

  switch (zustand) {

    case SCHARF:
      // Ueberwachung aktiv. Jede Belegung und jede neue Sensorstoerung loest Alarm aus.
      if (!melodieLaeuft) buzzer(BUZZER_STILL);
      if (wartenBisFrei) {
        if (millis() - letzteBelegung >= FREI_RUHE_MS) {
          wartenBisFrei = false;
          Serial.println(F("Durchgang frei - Anlage ueberwacht wieder"));
        }
      } else if (belegtJetzt) {
        setzeZustand(ALARM);
      } else if (neueStoerung()) {
        Serial.println(F("Alarm wegen Sensorstoerung"));
        setzeZustand(ALARM);
      }
      break;

    case FREI: {
      /* Freigegeben. Das leise Ticken erinnert daran, dass die Anlage
         gerade nicht ueberwacht. FREI haelt MINDESTENS freigabeS, egal was
         die Sensoren sehen - waehrend der Freigabe darf die Anlage unter
         keinen Umstaenden ausloesen.                                        */
      unsigned long seit = imZustandSeit();
      if (!melodieLaeuft) {
        if (FREI_TICK_MS > 0) piepMuster(BUZZER_LEISE, FREI_TICK_MS, FREI_TICK_PAUSE_MS);
        else                  buzzer(BUZZER_STILL);
      }
      if (seit >= freigabeMaxS * 1000UL) {
        // Sicherheitsnetz: Eine vergessene Freigabe schaltet die Anlage nicht dauerhaft ab
        Serial.println(F("Freigabe abgelaufen (Hoechstdauer)"));
        setzeZustand(SCHARF);
      } else if (seit >= freigabeS * 1000UL && millis() - letzteBelegung >= FREI_RUHE_MS) {
        // Nach der Mindestzeit erst scharf schalten, wenn der Durchgang eine
        // Weile leer ist - sonst schluege der Sensor sofort beim Umschalten an.
        Serial.println(F("Freigabe abgelaufen"));
        setzeZustand(SCHARF);
      }
      break;
    }

    case ALARM:
      /* Der Alarm laeuft zeitbegrenzt und schaerft danach selbst wieder.
         Ein dauerhaft laufender Signalgeber waere weder zulaessig noch
         sinnvoll: Er wuerde die Nachbarschaft belasten und nach kurzer Zeit
         ignoriert. Steht danach noch jemand im Durchgang, geht es sofort
         wieder los.                                                         */
      if (!melodieLaeuft) piepMuster(BUZZER_VOLL, 150, 150);
      if (imZustandSeit() >= alarmS * 1000UL) setzeZustand(SCHARF);
      break;
  }
}

/* ---------------------------------------------------------------------------
   VERBINDUNG ZUM KAMERAKNOTEN
   --------------------------------------------------------------------------- */

// Wertet eine vollstaendig empfangene Zeile aus. Unbekannte Zeilen werden ignoriert.
void linkZeileAuswerten(const char *zeile) {
  if (strcmp(zeile, "FREI") == 0) {
    Serial.println(F("Freigabe vom Dashboard"));
    freigeben();
  } else if (strcmp(zeile, "KLINGEL") == 0) {
    Serial.println(F("Es hat geklingelt"));
    if (zustand != ALARM) tonKlingel();   // Alarm hat Vorrang vor der Klingel
  } else if (strncmp(zeile, "IP:", 3) == 0) {
    const char *ip = zeile + 3;
    if (strcmp(ip, dashboardIp) != 0) {
      strncpy(dashboardIp, ip, sizeof(dashboardIp) - 1);
      dashboardIp[sizeof(dashboardIp) - 1] = '\0';
      Serial.printf("Kamera-Dashboard: http://%s\n", dashboardIp);
      Serial.println(F("                  oder http://alarmanlage.local"));
    }
  } else if (strcmp(zeile, "EINST?") == 0) {
    einstellungenSenden();
  } else if (strncmp(zeile, "ZEITEN:", 7) == 0) {
    unsigned int mind, hoechst, alarm;
    if (sscanf(zeile + 7, "%u,%u,%u", &mind, &hoechst, &alarm) == 3) {
      zeitenSetzen(mind, hoechst, alarm);
      einstellungenSpeichern();
      Serial.printf("Zeiten im Dashboard geaendert: Freigabe %u-%u s, Alarm %u s\n",
                    freigabeS, freigabeMaxS, alarmS);
    }
    einstellungenSenden();          // Antwort mit den Werten, die jetzt wirklich gelten
  } else if (strncmp(zeile, "PIN:", 4) == 0) {
    if (pinGueltig(zeile + 4)) {
      strcpy(pin, zeile + 4);       // Laenge ist durch pinGueltig() auf 8 begrenzt
      fehlversuche = 0;
      einstellungenSpeichern();
      camLink.print("PIN:OK\r\n");
      Serial.println(F("PIN im Dashboard geaendert"));
    } else {
      camLink.print("PIN:FEHLER\r\n");
    }
  }
}

/* Liest zeichenweise aus dem Empfangspuffer der Softwareschnittstelle.
   Die Funktion blockiert nicht: Sie verarbeitet nur, was bereits angekommen
   ist, und kehrt sonst sofort zurueck. Zeilenende ist das Zeilenvorschub-
   zeichen; ein Wagenruecklauf davor wird verworfen. Zu lange Zeilen werden
   abgeschnitten, damit der feste Puffer nicht ueberlaeuft.                  */
void linkBedienen() {
  while (camLink.available()) {
    char c = camLink.read();
    if (c == '\n') {
      linkPuffer[linkLaenge] = '\0';
      if (linkLaenge > 0) linkZeileAuswerten(linkPuffer);
      linkLaenge = 0;
    } else if (c != '\r' && linkLaenge < sizeof(linkPuffer) - 1) {
      linkPuffer[linkLaenge++] = c;
    }
  }
}

/* ---------------------------------------------------------------------------
   BEDIENUNG UEBER DAS TASTENFELD
   --------------------------------------------------------------------------- */

void eingabeLoeschen() {
  eingabeLaenge = 0;
  eingabe[0] = '\0';
}

/* Laufzeitunabhaengiger Vergleich der PIN.
   Ein gewoehnliches strcmp() bricht beim ersten abweichenden Zeichen ab.
   Die Vergleichsdauer haengt dann davon ab, wie viele Zeichen am Anfang
   stimmen, und verraet einem Angreifer mit genauer Zeitmessung Stelle fuer
   Stelle den Code (Seitenkanalangriff ueber die Laufzeit). Diese Variante
   vergleicht immer alle Stellen und verodert die Unterschiede - die
   Laufzeit ist damit unabhaengig davon, wo die Eingabe abweicht.
   Praktisch ist das Risiko am Tastenfeld gering, weil dort niemand genau
   genug messen kann. Es gehoert aber zum sauberen Umgang mit Geheimnissen
   und kostet nichts.                                                       */
bool pinStimmt(const char *eingegeben) {
  size_t laenge = strlen(pin);
  if (strlen(eingegeben) != laenge) return false;
  uint8_t unterschied = 0;
  for (size_t i = 0; i < laenge; i++) {
    unterschied |= (uint8_t)(eingegeben[i] ^ pin[i]);
  }
  return unterschied == 0;
}

void keypadBedienen() {
  unsigned long jetzt = millis();

  // Angefangene Eingabe verfaellt, damit kein halber Code stehen bleibt
  if (eingabeLaenge > 0 && jetzt - letzteTaste > EINGABE_TIMEOUT_MS) {
    eingabeLoeschen();
    Serial.println(F("Eingabe verworfen (Timeout)"));
  }

  char taste = keypad.getKey();
  if (!taste) return;

  /* Ueberlaufsicherer Zeitvergleich.
     millis() laeuft nach rund 49,7 Tagen ueber und beginnt wieder bei null.
     Ein Vergleich mit einem Endzeitpunkt ("jetzt < gesperrtBis") wuerde die
     Sperre in diesem Moment aufheben oder endlos machen. Die Differenz
     zweier vorzeichenloser Werte ("jetzt - gesperrtSeit") ist dagegen auch
     ueber den Ueberlauf hinweg richtig - Modulo-Arithmetik.               */
  if (gesperrt && jetzt - gesperrtSeit < SPERRE_MS) {
    Serial.println(F("Tastenfeld gesperrt"));
    tonFehler();
    return;
  }
  gesperrt = false;

  letzteTaste = jetzt;

  if (taste == '*') {                        // Eingabe verwerfen
    eingabeLoeschen();
    tonTastendruck();
    Serial.println(F("Eingabe geloescht"));
    return;
  }

  if (taste == '#') {                        // Eingabe bestaetigen
    if (pinStimmt(eingabe)) {
      Serial.println(F("PIN richtig"));
      fehlversuche = 0;
      eingabeLoeschen();
      freigeben();
    } else {
      fehlversuche++;
      Serial.printf("PIN falsch (%d von %d)\n", fehlversuche, MAX_FEHLVERSUCHE);
      eingabeLoeschen();
      tonFehler();
      /* Sperre nach mehreren Fehlversuchen.
         Verlangsamt das systematische Durchprobieren (Brute Force) erheblich:
         Bei vier Stellen aus 14 Tasten gibt es 14^4 = 38 416 Kombinationen.
         Mit fuenf Versuchen je Minute dauert das Durchprobieren im Mittel
         rund 64 Stunden.                                                    */
      if (fehlversuche >= MAX_FEHLVERSUCHE) {
        gesperrt     = true;
        gesperrtSeit = jetzt;
        fehlversuche = 0;
        Serial.println(F("Zu viele Fehlversuche - Tastenfeld 60 s gesperrt"));
      }
    }
    return;
  }

  tonTastendruck();                          // Zeichen anhaengen
  if (eingabeLaenge < sizeof(eingabe) - 1) {
    eingabe[eingabeLaenge++] = taste;
    eingabe[eingabeLaenge] = '\0';
  } else {
    eingabeLoeschen();                       // Puffer voll, Eingabe verwerfen
    tonFehler();
  }
}

/* ---------------------------------------------------------------------------
   INNENTASTER

   Der Taster gibt die Anlage frei - ein verfaelschter Lesewert darf das
   nicht. Zwei Schutzmassnahmen:
    - Pruefbit: P0 ist unbeschaltet und liest immer HIGH. Ist es LOW (etwa
      0x00 bei einer gestoerten Abfrage), wird der Wert verworfen.
    - Bestaetigung: Der Taster muss bei zwei Abfragen in Folge (20 ms
      Abstand) gedrueckt sein. Das entprellt zugleich den mechanischen
      Kontakt.
   Ausgewertet wird die Flanke: Nur der Wechsel von "nicht gedrueckt" nach
   "gedrueckt" loest aus. Ohne Flankenauswertung wuerde ein gehaltener
   Taster dauernd freigeben.
   --------------------------------------------------------------------------- */

bool innentasterGedrueckt(uint8_t io) {
  return (io & (1 << P_PRUEF)) && !(io & (1 << P_TASTER));   // aktiv LOW
}

void innentasterBedienen(unsigned long jetzt) {
  static unsigned long letzteAbfrage = 0;

  if (jetzt - letzteAbfrage < IO_INTERVALL_MS) return;
  letzteAbfrage = jetzt;

  uint8_t io = ioLesen();
  if (!(io & (1 << P_PRUEF))) return;        // gestoerte Abfrage verwerfen

  if (!innentasterGedrueckt(io)) {
    tasterGedrueckt = 0;
  } else if (tasterGedrueckt < 2 && ++tasterGedrueckt == 2) {
    Serial.println(F("Innentaster gedrueckt"));
    freigeben();
  }
}

/* ---------------------------------------------------------------------------
   SETUP
   --------------------------------------------------------------------------- */

void setup() {
  /* Buzzer zuerst ausschalten. Serial nur zum Senden oeffnen: Mit normalem
     Serial.begin() gehoert der RX-Pin dem UART, der USB-Seriell-Wandler
     zieht ihn auf HIGH, und der Buzzer wuerde bei jedem Start losheulen.   */
  pinMode(PIN_BUZZER, OUTPUT);
  digitalWrite(PIN_BUZZER, LOW);
  analogWriteRange(1023);            // fester PWM-Bereich fuer BUZZER_LEISE_PWM, unabhaengig von der Core-Version

  Serial.begin(115200, SERIAL_8N1, SERIAL_TX_ONLY);
  delay(200);
  Serial.println(F("\n\nAlarmanlage Hauptknoten startet"));
  einstellungenLaden();

  /* Der Hauptknoten braucht kein WLAN. Der Funkteil wird abgeschaltet: Das
     spart rund 70 mA und haelt den Prozessor frei von Funk-Interrupts, die
     die Laufzeitmessung stoeren koennten. persistent(false) verhindert
     zusaetzlich, dass bei jedem Start unnoetig in den Flash geschrieben
     wird.                                                                  */
  WiFi.persistent(false);
  WiFi.mode(WIFI_OFF);
  WiFi.forceSleepBegin();
  delay(1);

  camLink.begin(9600, SWSERIAL_8N1, PIN_LINK_RX, PIN_LINK_TX, false);

  i2cStarten();
  ioSchreiben(0xFF);                 // zweiter Expander: alle Pins als Eingang

  // Innentaster beim Einschalten gedrueckt: PIN und Zeiten auf die
  // Startwerte zuruecksetzen - der Weg, wenn die PIN vergessen ist
  bool zurueckgesetzt = false;
  if (innentasterGedrueckt(ioLesen())) {
    einstellungenStandard();
    einstellungenSpeichern();
    zurueckgesetzt  = true;
    tasterGedrueckt = 2;             // zaehlt erst nach dem Loslassen wieder als Freigabe
    Serial.println(F("Innentaster beim Start gedrueckt - PIN und Zeiten auf Startwerte zurueckgesetzt"));
  }

  keypad.begin();
  keypad.setDebounceTime(30);        // mechanisches Prellen der Tasten ausblenden

  pinMode(PIN_TRIG, OUTPUT);
  digitalWrite(PIN_TRIG, LOW);
  for (uint8_t i = 0; i < 4; i++) pinMode(PIN_ECHO[i], INPUT);

  grundlinieMessen();
  eingabeLoeschen();
  zustandSeit = millis();
  zustandSenden();
  einstellungenSenden();
  Serial.println(F(">> SCHARF"));
  Serial.println(F("Bereit - PIN eingeben, mit # bestaetigen"));
  if (zurueckgesetzt) tonOk();
}

/* ---------------------------------------------------------------------------
   HAUPTSCHLEIFE

   Die Schleife ist durchgaengig nicht blockierend aufgebaut: kein delay(),
   keine Warteschleife. Jede Teilaufgabe prueft anhand von millis(), ob sie
   an der Reihe ist, und kehrt sonst sofort zurueck (kooperatives
   Multitasking). Nur so koennen Messung, Tastenfeld, serielle Verbindung
   und Tonausgabe scheinbar gleichzeitig laufen.

   Einzige Ausnahme ist die Echomessung in alleMessen(), die prinzipbedingt
   auf das Echo warten muss - im Normalfall rund 5 ms, hoechstens
   ECHO_TIMEOUT_US.
   --------------------------------------------------------------------------- */

void loop() {
  unsigned long jetzt = millis();

  sensorenMessen(jetzt);
  keypadBedienen();
  linkBedienen();
  innentasterBedienen(jetzt);

  // Lebenszeichen an den Kameraknoten
  static unsigned long letzteZustandsMeldung = 0;
  if (jetzt - letzteZustandsMeldung >= ZUSTAND_INTERVALL_MS) {
    letzteZustandsMeldung = jetzt;
    zustandSenden();
  }

  zustandBedienen();
  melodieBedienen();
}
