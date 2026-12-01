/* ===========================================================================
   ALARMANLAGE - HAUPTKNOTEN
   Lernfeld 7, Cyber-Physische Systeme
   Autoren:      Nico Arndt, Mats Packruhn (Klasse AIFS51)
   ---------------------------------------------------------------------------
   Board:        NodeMCU 1.0 (ESP-12E Module), ESP8266 mit 80 MHz
   Bibliotheken: Keypad (Mark Stanley, Alexander Brevig)
                 Keypad_I2C (Joe Young)
                 ESP8266WiFi, Wire, SoftwareSerial (im Boardpaket enthalten)
   ---------------------------------------------------------------------------

   AUFGABE DES KNOTENS

   Dieser Knoten bildet die vollstaendige Wirkkette eines cyber-physischen
   Systems ab:

       SENSORIK          VERARBEITUNG            AKTORIK
       ---------------   ---------------------   -------------------
       4x HC-SR04        ESP8266                 Buzzer (Signalton)
       4x4-Tastenfeld    Zustandsautomat         Meldung an die Kamera
       Innentaster       Plausibilisierung

   Die physikalische Groesse "Abstand" wird gemessen, im Mikrocontroller zu
   der logischen Aussage "Durchgang belegt" verdichtet und loest ueber den
   Aktor eine Reaktion in der physischen Welt aus. Genau dieser geschlossene
   Kreis ist das Kennzeichen eines cyber-physischen Systems.

   Die gesamte Alarmlogik liegt bewusst hier und nicht im Kameraknoten.
   Faellt das WLAN, der Router oder der ESP32-CAM aus, ueberwacht und
   alarmiert die Anlage unveraendert weiter. Der Kameraknoten ist reiner
   Komfort, keine Voraussetzung. Fachbegriff: die sicherheitsrelevante
   Funktion ist nicht von einer unzuverlaessigen Komponente abhaengig.

   ---------------------------------------------------------------------------
   ZUSTANDSAUTOMAT (endlicher Automat, finite state machine)

   Drei Zustaende, die Uebergaenge sind unten in loop() umgesetzt:

       Zustand   Bedeutung                    Aktor
       --------  ---------------------------  --------------------------
       SCHARF    Durchgang wird ueberwacht    still
       FREI      Durchgang ist freigegeben    langsames Piepen
       ALARM     unerlaubter Durchgang        schnelles Piepen, bis zur
                                              Freigabe

       von      nach     Ausloeser
       -------  -------  --------------------------------------------
       SCHARF   ALARM    Durchgang belegt
       SCHARF   FREI     richtige PIN, Innentaster oder Dashboard
       FREI     SCHARF   Durchgang benutzt und wieder frei, oder
                         Freigabe nach 20 s ungenutzt abgelaufen
       ALARM    FREI     richtige PIN, Innentaster oder Dashboard

   Ein Alarm endet nur durch eine Freigabe, nie von selbst nach einer Zeit.

   ---------------------------------------------------------------------------
   VERKABELUNG

       Signal                       NodeMCU   GPIO
       ---------------------------  --------  ----
       SDA (beide Portexpander)     D1          5
       SCL (beide Portexpander)     D2          4
       TRIG (alle vier Sensoren)    D8         15
       ECHO Sensor 1 (ueber Teiler) D5         14
       ECHO Sensor 2 (ueber Teiler) D6         12
       ECHO Sensor 3 (ueber Teiler) D7         13
       ECHO Sensor 4 (ueber Teiler) D0         16
       Link RX (vom ESP32-CAM)      D3          0
       Link TX (zum ESP32-CAM)      D4          2
       Buzzer S (aktiver Buzzer)    RX          3

   Der aktive Buzzer haengt direkt am NodeMCU: + (Mitte) an 3V3, - an GND,
   S an RX. S = HIGH schaltet den Ton ein.

   WICHTIG beim Flashen: Der Buzzer-Draht an RX und der Link-Draht an D3
   muessen vor jedem Upload abgezogen werden, sonst schlaegt der Upload
   fehl - beide Pins werden vom Programmer benutzt.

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
   Teiler, dort sendet der 3,3-V-Mikrocontroller an den 5-V-Sensor, und
   3,3 V liegen ueber der Umschaltschwelle des HC-SR04.

   ---------------------------------------------------------------------------
   PROTOKOLL ZUM KAMERAKNOTEN

   Asynchron seriell, 9600 Baud, 8N1, zeilenweise im Klartext. Bewusst
   einfach gehalten, damit es mit einem Terminalprogramm mitlesbar und
   damit pruefbar ist.

       Richtung            Nachricht      Bedeutung
       ------------------  -------------  --------------------------------
       ESP8266 -> CAM      Z:0 Z:1 Z:2    Zustand, alle 2 s und bei jeder
                                          Aenderung (Lebenszeichen)
       CAM -> ESP8266      FREI           Freigabe aus dem Dashboard
       CAM -> ESP8266      KLINGEL        Klingelknopf gedrueckt
       CAM -> ESP8266      IP:x.x.x.x     Adresse des Dashboards

   Das zyklische Lebenszeichen erlaubt dem Kameraknoten zu erkennen, ob die
   Alarmanlage ueberhaupt noch antwortet. Bleibt es aus, zeigt das Dashboard
   "Anlage nicht verbunden" statt eines veralteten Zustands.

   ---------------------------------------------------------------------------
   HINWEIS VOR DER ABGABE
   Im Konfigurationsblock steht die PIN im Klartext. Fuer eine Abgabe
   gegebenenfalls durch einen Platzhalter ersetzen.
   =========================================================================== */

#include <ESP8266WiFi.h>
#include <Wire.h>
#include <Keypad_I2C.h>
#include <Keypad.h>
#include <SoftwareSerial.h>

/* ---------------------------------------------------------------------------
   KONFIGURATION
   Alle Werte, die man im Betrieb anpassen moechte, stehen an einer Stelle.
   --------------------------------------------------------------------------- */

const char PIN_CODE[] = "1234";                  // Zugangscode am Tastenfeld

const int  SCHWELLE_CM = 15;                     // so viel naeher als die
                                                 // Grundlinie gilt als belegt
const unsigned long FREIGABE_MS        = 20000;  // Freigabe laeuft ab
const unsigned long DURCHGANG_ENDE_MS  = 2000;   // so lange frei = durch
const unsigned long EINGABE_TIMEOUT_MS = 5000;   // angefangene PIN verfaellt
const uint8_t       MAX_FEHLVERSUCHE   = 5;      // dann Tastensperre
const unsigned long SPERRE_MS          = 60000;  // Dauer der Tastensperre

/* Plausibilisierung der Sensorwerte.
   Ein einzelner Messwert kann durch ein Streuecho oder eine Reflexion an
   einer Kante falsch sein. Der Zustand eines Sensors wechselt deshalb erst,
   wenn mehrere aufeinanderfolgende Messungen uebereinstimmen. Das ist
   dasselbe Prinzip wie das Entprellen eines mechanischen Tasters, nur auf
   einen Messwert angewandt.

   Zeitrechnung: vier Sensoren werden nacheinander im Abstand MESS_INTERVALL_MS
   abgefragt, ein einzelner Sensor also alle 4 * 50 ms = 200 ms. Bei zwei
   geforderten Bestaetigungen loest der Alarm spaetestens 400 ms nach dem
   Betreten der Messlinie aus. Fuer einen Tuerdurchgang ist das unkritisch,
   der Gewinn an Fehlalarmfestigkeit dagegen erheblich.
   Auf 1 setzen schaltet die Plausibilisierung ab.                            */
const uint8_t BESTAETIGUNGEN = 2;

/* Messtakt. Jeder Sensor muss genug Zeit haben, bis sein eigenes Echo
   abgeklungen ist, sonst misst er den Nachhall des vorherigen Pings. Das
   Datenblatt empfiehlt mindestens 60 ms. Da reihum gemessen wird, liegen
   zwischen zwei Messungen desselben Sensors 4 * 50 ms = 200 ms.             */
const unsigned long MESS_INTERVALL_MS    = 50;
const unsigned long ZUSTAND_INTERVALL_MS = 2000;  // Lebenszeichen zur Kamera

/* Maximale Wartezeit auf ein Echo.
       Reichweite = Schallgeschwindigkeit * Zeit / 2
       2,0 m      = 343 m/s * 11,7 ms / 2
   Eine Tueroeffnung ist unter einem Meter breit, 2 m Reichweite genuegt also
   mit Reserve. Der Wert begrenzt zugleich, wie lange pulseIn() den Programm-
   ablauf anhaelt, wenn ein Sensor gar nichts zurueckliefert. Mit 12 ms statt
   der frueheren 25 ms halbiert sich diese Blockierzeit, das Tastenfeld
   reagiert spuerbar fluessiger.                                             */
const unsigned long ECHO_TIMEOUT_US = 12000UL;

/* Sabotageerkennung.
   Liefert ein Sensor kein gueltiges Echo (Kabel abgezogen, Sensor
   zugeklebt, abgedeckt oder weggedreht), waere seine Messlinie ohne diese
   Pruefung dauerhaft "frei" und die Anlage an dieser Stelle blind. Bleibt
   ein Sensor im Zustand SCHARF laenger als SABOTAGE_MS ohne gueltigen
   Messwert, loest die Anlage deshalb Alarm aus.

   Ein einzelnes fehlendes Echo ist im Betrieb normal (schraege Reflexion,
   Stoerschall). 3 s entsprechen bei 200 ms je Sensor 15 Fehlmessungen in
   Folge - das passiert nur, wenn wirklich etwas nicht stimmt.

   Jede Stoerung loest nur einmal Alarm aus, damit ein defekter Sensor nicht
   nach jeder Freigabe erneut alarmiert. Erst wenn der Sensor wieder ein
   gueltiges Echo liefert, ist er erneut "scharf". Sensoren, die schon beim
   Start kein Echo hatten, nimmt die Sabotageerkennung aus; das meldet der
   serielle Monitor beim Start.
   Auf 0 setzen schaltet die Sabotageerkennung ab.                           */
const unsigned long SABOTAGE_MS = 3000;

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

/* Der Buzzer haengt direkt am ESP, am Pin RX (GPIO3). Alle anderen GPIOs
   sind durch Sensoren, I2C und die Verbindung zum Kameraknoten belegt. RX
   ist frei, weil der serielle Monitor nur sendet: Serial wird in setup()
   mit SERIAL_TX_ONLY geoeffnet. HIGH am Pin schaltet den Ton ein.          */
const uint8_t PIN_BUZZER  = 3;    // RX, S-Pin des aktiven Buzzers

/* Pin am zweiten Portexpander. P0 bleibt frei.                              */
const uint8_t P_TASTER = 1;

/* Der ESP8266 hat nur eine vollwertige UART, die bereits fuer den seriellen
   Monitor belegt ist. Die Verbindung zum Kameraknoten laeuft deshalb ueber
   eine in Software nachgebildete Schnittstelle. 9600 Baud sind bewusst
   niedrig gewaehlt: Softwareschnittstellen erzeugen die Bitzeiten durch
   Abzaehlen von Prozessortakten und werden bei hohen Baudraten unzuverlaessig,
   sobald anderer Code dazwischenfunkt.                                      */
SoftwareSerial camLink;

/* ---------------------------------------------------------------------------
   MATRIXTASTATUR

   Ein 4x4-Tastenfeld hat 16 Tasten, aber nur 8 Anschluesse. Die Tasten sitzen
   an den Kreuzungspunkten von vier Zeilen und vier Spalten. Die Bibliothek
   legt reihum eine Zeile auf LOW und liest die vier Spalten; die Spalte, die
   dabei auf LOW geht, bestimmt zusammen mit der Zeile die gedrueckte Taste.
   Dieses Scanverfahren spart Anschluesse, kostet aber acht GPIOs - mehr als
   der NodeMCU neben Sensoren und Buzzer frei haette. Deshalb sitzt das
   Tastenfeld an einem Portexpander: der I2C-Bus braucht nur zwei Leitungen
   fuer beliebig viele Teilnehmer.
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
   --------------------------------------------------------------------------- */

enum Zustand { SCHARF, FREI, ALARM };
Zustand zustand = SCHARF;

int     grundlinie[4];                      // Ruheabstand je Sensor in cm
bool    belegt[4]  = { false, false, false, false };
uint8_t bestaetigt[4] = { 0, 0, 0, 0 };     // Zaehler fuer die Plausibilisierung
unsigned long letzteGueltigeMessung[4] = { 0, 0, 0, 0 };  // fuer die Sabotageerkennung
bool    sensorHatteEcho[4]  = { false, false, false, false }; // beim Start gemessen
bool    stoerungGemeldet[4] = { false, false, false, false }; // je Stoerung ein Alarm

uint8_t       aktuellerSensor   = 0;
unsigned long letzteMessung     = 0;
unsigned long zustandSeit       = 0;
unsigned long freiSeit          = 0;
bool          durchgangBegonnen = false;

char          eingabe[9];                   // PIN-Puffer, 8 Zeichen plus Null
uint8_t       eingabeLaenge = 0;
unsigned long letzteTaste   = 0;
uint8_t       fehlversuche  = 0;
unsigned long gesperrtBis   = 0;

/* Eingangspuffer fuer die Zeilen vom Kameraknoten.
   Bewusst ein festes Zeichenfeld und kein String-Objekt: Strings fordern bei
   jedem Anhaengen neuen Speicher an und geben den alten frei. Auf einem
   ESP8266 mit rund 40 kB Heap zerstueckelt das im Dauerbetrieb den Speicher
   (Heap-Fragmentierung), bis irgendwann eine Anforderung fehlschlaegt,
   obwohl in Summe noch genug frei waere. Ein festes Feld kann das nicht.   */
char   linkPuffer[48];
size_t linkLaenge = 0;
char   dashboardIp[20] = "";

/* Zustand der Pins des zweiten Expanders.
   Der PCF8574 kennt keine einzeln adressierbaren Pins: man schreibt immer
   alle acht Bits auf einmal. Bit = 1 bedeutet HIGH beziehungsweise Eingang,
   Bit = 0 bedeutet nach Masse gezogen. Alle Pins bleiben hier Eingaenge,
   der Innentaster an P1 wird nur gelesen.                                   */
uint8_t ioZustand = 0xFF;

bool          buzzerAn      = false;
unsigned long buzzerWechsel = 0;

/* Tonfolgen werden nicht mit delay() abgespielt, sondern als kleine
   Ablaufsteuerung: melodieBedienen() prueft bei jedem Schleifendurchlauf, ob
   der naechste Schritt faellig ist. Waehrend ein Bestaetigungston laeuft,
   messen die Sensoren also weiter und das Tastenfeld bleibt bedienbar.      */
struct TonSchritt { uint16_t anMs; uint16_t ausMs; };
TonSchritt    melodie[6];
uint8_t       melodieLaenge  = 0;
uint8_t       melodieIndex   = 0;
bool          melodieLaeuft  = false;
unsigned long melodieWechsel = 0;
bool          melodiePhaseAn = false;

/* ---------------------------------------------------------------------------
   I2C-BUS UND PORTEXPANDER
   --------------------------------------------------------------------------- */

/* Prueft, ob ein Teilnehmer auf eine Adresse antwortet.
   Dazu wird ein leeres Telegramm adressiert und abgeschickt. Rueckgabe 0
   bedeutet, dass ein Baustein das Bestaetigungsbit gesetzt hat.            */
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
  Wire.setClock(100000);            // Standard Mode, 100 kHz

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
  for (uint8_t adr = 0x08; adr < 0x78; adr++) {
    if (i2cGeraetDa(adr)) {
      Serial.printf(" 0x%02X", adr);
      anzahl++;
    }
  }
  if (anzahl == 0) Serial.print(F(" keine"));
  Serial.println();

  bool keypadDa = i2cGeraetDa(ADR_KEYPAD);
  bool ioDa     = i2cGeraetDa(ADR_IO);
  Serial.printf("Expander Tastenfeld    (0x%02X): %s\n", ADR_KEYPAD, keypadDa ? "ok" : "FEHLT");
  Serial.printf("Expander Innentaster   (0x%02X): %s\n", ADR_IO, ioDa ? "ok" : "FEHLT");

  if (keypadDa && !ioDa) {
    Serial.println(F("  -> Vermutlich haben beide Expander dieselbe Adresse."));
    Serial.println(F("     Beim zweiten die A0-Kappe auf die Plusseite umsetzen."));
  } else if (!keypadDa && !ioDa) {
    Serial.println(F("  -> Kein Expander antwortet: VCC (3V3), GND, SDA (D1), SCL (D2) pruefen."));
  }
}

// Schreibt den gespiegelten Portzustand als ein Byte auf den Expander
void ioSchreiben() {
  Wire.beginTransmission(ADR_IO);
  Wire.write(ioZustand);
  Wire.endTransmission();
}

// Liest alle acht Pins des Expanders als ein Byte
uint8_t ioLesen() {
  Wire.requestFrom(ADR_IO, (uint8_t)1);
  if (Wire.available()) return Wire.read();
  return 0xFF;                       // kein Teilnehmer: alles als HIGH werten
}

/* ---------------------------------------------------------------------------
   AKTORIK: BUZZER
   --------------------------------------------------------------------------- */

void tonAn() {
  if (buzzerAn) return;
  digitalWrite(PIN_BUZZER, HIGH);    // HIGH am S-Pin = Ton an
  buzzerAn = true;
}

void tonAus() {
  if (!buzzerAn) return;
  digitalWrite(PIN_BUZZER, LOW);     // LOW am S-Pin = Ton aus
  buzzerAn = false;
}

void melodieStarten(const TonSchritt *schritte, uint8_t anzahl) {
  if (anzahl > 6) anzahl = 6;
  for (uint8_t i = 0; i < anzahl; i++) melodie[i] = schritte[i];
  melodieLaenge  = anzahl;
  melodieIndex   = 0;
  melodieLaeuft  = true;
  melodiePhaseAn = true;
  melodieWechsel = millis();
  buzzerAn = false;                  // erzwingt, dass tonAn() wirklich schaltet
  tonAn();
}

// Spielt die laufende Tonfolge Schritt fuer Schritt ab, ohne zu warten
void melodieBedienen() {
  if (!melodieLaeuft) return;
  unsigned long jetzt = millis();
  const TonSchritt &s = melodie[melodieIndex];

  if (melodiePhaseAn && jetzt - melodieWechsel >= s.anMs) {
    tonAus();
    melodiePhaseAn = false;
    melodieWechsel = jetzt;
  } else if (!melodiePhaseAn && jetzt - melodieWechsel >= s.ausMs) {
    melodieIndex++;
    if (melodieIndex >= melodieLaenge) {
      melodieLaeuft = false;
      buzzerWechsel = jetzt;
      return;
    }
    tonAn();
    melodiePhaseAn = true;
    melodieWechsel = jetzt;
  }
}

// Dauerndes Piepmuster fuer FREI und ALARM, ebenfalls ohne delay()
void piepMuster(unsigned int anMs, unsigned int ausMs) {
  unsigned long jetzt = millis();
  if (buzzerAn && jetzt - buzzerWechsel >= anMs) {
    tonAus();
    buzzerWechsel = jetzt;
  } else if (!buzzerAn && jetzt - buzzerWechsel >= ausMs) {
    tonAn();
    buzzerWechsel = jetzt;
  }
}

// Die vier Signale der Anlage, akustisch klar unterscheidbar
void tonTastendruck() { static const TonSchritt m[] = { {40, 0} };                          melodieStarten(m, 1); }
void tonOk()          { static const TonSchritt m[] = { {80, 60}, {80, 60}, {200, 0} };     melodieStarten(m, 3); }
void tonFehler()      { static const TonSchritt m[] = { {300, 120}, {300, 0} };             melodieStarten(m, 2); }
void tonKlingel()     { static const TonSchritt m[] = { {200, 150}, {200, 150}, {200, 0} }; melodieStarten(m, 3); }

/* ---------------------------------------------------------------------------
   SENSORIK: ULTRASCHALL-LAUFZEITMESSUNG

   Der HC-SR04 sendet nach einem Startimpuls acht Schwingungen mit 40 kHz und
   legt seinen Echo-Ausgang fuer die Dauer der Schalllaufzeit auf HIGH. Aus
   dieser Zeit folgt der Abstand:

       s = v * t / 2          v = Schallgeschwindigkeit, t = gemessene Zeit
                              geteilt durch 2, weil der Schall hin und zurueck
                              laeuft

   Mit v = 343 m/s bei 20 Grad Celsius ergibt sich

       s[cm] = t[us] * 0,0343 / 2 = t[us] / 58,3

   Daher der Teiler 58 im Code.

   Messunsicherheit: Die Schallgeschwindigkeit haengt von der Temperatur ab,
   naeherungsweise v = (331,3 + 0,606 * T) m/s. Zwischen 0 und 30 Grad
   schwankt sie um rund 6 Prozent, bei 90 cm Messstrecke also um etwa 5 cm.
   Die Ausloeseschwelle von 15 cm liegt bewusst darueber. Eine Kompensation
   waere mit einem Temperatursensor moeglich und ist hier nicht umgesetzt.
   --------------------------------------------------------------------------- */

/* Misst einen Sensor und liefert den Abstand in cm, oder -1 wenn kein Echo
   kam. Alle vier Sensoren teilen sich eine Trigger-Leitung und werden
   nacheinander ausgewertet, dadurch stoeren sie sich nicht gegenseitig.     */
int messen(uint8_t i) {
  digitalWrite(PIN_TRIG, LOW);
  delayMicroseconds(3);              // definierter Ruhepegel vor dem Impuls
  digitalWrite(PIN_TRIG, HIGH);
  delayMicroseconds(10);             // Startimpuls, Datenblatt fordert >= 10 us
  digitalWrite(PIN_TRIG, LOW);

  unsigned long dauer = pulseIn(PIN_ECHO[i], HIGH, ECHO_TIMEOUT_US);
  if (dauer == 0) return -1;         // nichts empfangen oder ausserhalb der
                                     // eingestellten Reichweite
  return (int)(dauer / 58);          // Mikrosekunden in Zentimeter
}

/* Nimmt im Leerlauf den Ruheabstand jedes Sensors auf.
   Erkannt wird spaeter nicht ein absoluter Abstand, sondern die Abweichung
   davon. Dadurch passt sich die Anlage von selbst an die Breite des
   Tuerrahmens an und muss nicht eingemessen werden.
   Je Sensor werden zehn Werte gemittelt, um Ausreisser zu daempfen.         */
void grundlinieMessen() {
  Serial.println(F("Grundlinie wird gemessen - Durchgang bitte frei halten."));
  for (uint8_t i = 0; i < 4; i++) {
    long summe   = 0;
    int  gueltig = 0;
    for (uint8_t n = 0; n < 10; n++) {
      int d = messen(i);
      if (d > 2 && d < 400) { summe += d; gueltig++; }
      delay(60);                     // Nachhall abklingen lassen
    }
    grundlinie[i] = gueltig ? (int)(summe / gueltig) : 200;
    letzteGueltigeMessung[i] = millis();
    sensorHatteEcho[i]       = gueltig > 0;
    if (gueltig) {
      Serial.printf("Sensor %d: Grundlinie %d cm (%d von 10 Messungen gueltig)\n",
                    i + 1, grundlinie[i], gueltig);
    } else {
      Serial.printf("Sensor %d: KEIN ECHO - 5 V, GND, Trig an D8 und Echo ueber "
                    "den Spannungsteiler pruefen\n", i + 1);
      if (SABOTAGE_MS) {
        Serial.println(F("  Sabotageerkennung fuer diesen Sensor aus."));
      }
    }
  }
}

/* Plausibilisierte Auswertung eines Messwerts.
   Der Rohwert gilt als "belegt", wenn der gemessene Abstand deutlich unter
   der Grundlinie liegt. Der gespeicherte Zustand wechselt aber erst, wenn
   der Rohwert BESTAETIGUNGEN mal hintereinander vom bisherigen Zustand
   abweicht. Ein einzelnes Streuecho veraendert damit nichts.                */
void sensorAuswerten(uint8_t i, int abstand) {
  if (abstand > 2) {                 // Sensor lebt
    letzteGueltigeMessung[i] = millis();
    stoerungGemeldet[i]      = false;
  }

  bool roh = (abstand > 2 && abstand < grundlinie[i] - SCHWELLE_CM);

  if (roh == belegt[i]) {
    bestaetigt[i] = 0;               // Zustand bestaetigt, Zaehler zuruecksetzen
  } else {
    bestaetigt[i]++;
    if (bestaetigt[i] >= BESTAETIGUNGEN) {
      belegt[i]     = roh;
      bestaetigt[i] = 0;
    }
  }
}

/* Liefert die Nummer (1-4) eines Sensors, der laenger als SABOTAGE_MS
   keinen gueltigen Messwert hatte und noch nicht gemeldet wurde, sonst 0.
   Der Sensor gilt danach als gemeldet. Ueberlaufsicher wie ueberall: es
   wird nur die Differenz zweier millis()-Werte ausgewertet.                 */
uint8_t sabotierterSensor() {
  if (SABOTAGE_MS == 0) return 0;
  unsigned long jetzt = millis();
  for (uint8_t i = 0; i < 4; i++) {
    if (sensorHatteEcho[i] && !stoerungGemeldet[i] &&
        jetzt - letzteGueltigeMessung[i] > SABOTAGE_MS) {
      stoerungGemeldet[i] = true;
      return i + 1;
    }
  }
  return 0;
}

// Der Durchgang gilt als belegt, sobald ein beliebiger Sensor anspricht
bool durchgangBelegt() {
  for (uint8_t i = 0; i < 4; i++) if (belegt[i]) return true;
  return false;
}

/* ---------------------------------------------------------------------------
   VERBINDUNG ZUM KAMERAKNOTEN
   --------------------------------------------------------------------------- */

void zustandSenden() {
  camLink.print("Z:");
  camLink.println((int)zustand);
}

/* Einziger Weg, den Zustand zu wechseln.
   Dass alle Uebergaenge durch diese Funktion laufen, verhindert vergessene
   Nebenwirkungen: Zeitstempel, Aktor und Meldung an die Kamera werden
   garantiert mitgefuehrt.                                                   */
void setzeZustand(Zustand neu) {
  if (zustand == neu) return;
  zustand           = neu;
  zustandSeit       = millis();
  durchgangBegonnen = false;
  melodieLaeuft     = false;
  tonAus();
  buzzerWechsel     = millis();
  zustandSenden();

  switch (zustand) {
    case SCHARF: Serial.println(F(">> SCHARF")); break;
    case FREI:   Serial.println(F(">> FREI"));   break;
    case ALARM:  Serial.println(F(">> ALARM"));  break;
  }
}

// Wertet eine vollstaendig empfangene Zeile aus
void linkZeileAuswerten() {
  if (strcmp(linkPuffer, "FREI") == 0) {
    Serial.println(F("Freigabe vom Dashboard"));
    setzeZustand(FREI);
    tonOk();
  } else if (strcmp(linkPuffer, "KLINGEL") == 0) {
    Serial.println(F("Es hat geklingelt"));
    if (zustand != ALARM) tonKlingel();   // Alarm hat Vorrang vor der Klingel
  } else if (strncmp(linkPuffer, "IP:", 3) == 0) {
    if (strcmp(linkPuffer + 3, dashboardIp) != 0) {
      strncpy(dashboardIp, linkPuffer + 3, sizeof(dashboardIp) - 1);
      dashboardIp[sizeof(dashboardIp) - 1] = '\0';
      Serial.print(F("Kamera-Dashboard: http://"));
      Serial.println(dashboardIp);
      Serial.println(F("                  oder http://alarmanlage.local"));
    }
  }
}

/* Liest zeichenweise aus dem Empfangspuffer der Softwareschnittstelle.
   Die Funktion blockiert nicht: sie verarbeitet nur, was bereits angekommen
   ist, und kehrt sonst sofort zurueck. Zeilenende ist das Zeilenvorschub-
   zeichen; ein Wagenruecklauf davor wird verworfen. Zu lange Zeilen werden
   abgeschnitten, damit der feste Puffer nicht ueberlaeuft.                  */
void linkBedienen() {
  while (camLink.available()) {
    char c = camLink.read();
    if (c == '\n') {
      linkPuffer[linkLaenge] = '\0';
      if (linkLaenge) linkZeileAuswerten();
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
   vergleicht immer alle Stellen und verodert die Unterschiede, die Laufzeit
   ist damit unabhaengig vom Inhalt.
   Praktisch ist das Risiko hier gering, weil ueber das Tastenfeld niemand
   genau genug messen kann. Es gehoert aber zum sauberen Umgang mit
   Geheimnissen und kostet nichts.                                           */
bool pinStimmt(const char *eingegeben) {
  size_t laenge = strlen(PIN_CODE);
  if (strlen(eingegeben) != laenge) return false;
  uint8_t unterschied = 0;
  for (size_t i = 0; i < laenge; i++) {
    unterschied |= (uint8_t)(eingegeben[i] ^ PIN_CODE[i]);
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
     Ein direkter Vergleich "jetzt < gesperrtBis" wuerde die Sperre in diesem
     Moment aufheben oder endlos machen. Die Differenz zweier vorzeichenloser
     Werte ist dagegen auch ueber den Ueberlauf hinweg korrekt, sobald man sie
     als vorzeichenbehaftet auswertet.                                       */
  if ((long)(gesperrtBis - jetzt) > 0) {
    Serial.println(F("Tastenfeld gesperrt"));
    tonFehler();
    return;
  }

  letzteTaste = jetzt;

  if (taste == '*') {                        // Eingabe verwerfen
    eingabeLoeschen();
    tonTastendruck();
    Serial.println(F("Eingabe geloescht"));
    return;
  }

  if (taste == '#') {                        // Eingabe bestaetigen
    if (pinStimmt(eingabe)) {
      Serial.println(F("PIN richtig - Freigabe"));
      fehlversuche = 0;
      eingabeLoeschen();
      setzeZustand(FREI);
      tonOk();
    } else {
      fehlversuche++;
      Serial.printf("PIN falsch (%d von %d)\n", fehlversuche, MAX_FEHLVERSUCHE);
      eingabeLoeschen();
      tonFehler();
      /* Sperre nach mehreren Fehlversuchen.
         Verlangsamt das systematische Durchprobieren erheblich: bei vier
         Stellen gibt es 10000 Kombinationen, mit fuenf Versuchen je Minute
         dauert das Durchprobieren im Mittel ueber 16 Stunden.               */
      if (fehlversuche >= MAX_FEHLVERSUCHE) {
        gesperrtBis  = jetzt + SPERRE_MS;
        fehlversuche = 0;
        Serial.println(F("Zu viele Fehlversuche - Tastenfeld gesperrt"));
      }
    }
    return;
  }

  tonTastendruck();                          // Ziffer anhaengen
  if (eingabeLaenge < sizeof(eingabe) - 1) {
    eingabe[eingabeLaenge++] = taste;
    eingabe[eingabeLaenge] = '\0';
  } else {
    eingabeLoeschen();                       // Puffer voll, Eingabe verwerfen
    tonFehler();
  }
}

/* ---------------------------------------------------------------------------
   SETUP
   --------------------------------------------------------------------------- */

void setup() {
  /* Buzzer zuerst ausschalten. Serial wird nur zum Senden geoeffnet: mit
     einem normalen Serial.begin() gehoert der RX-Pin dem UART, der
     USB-Wandler zieht ihn auf HIGH, und der Buzzer wuerde bei jedem Start
     dauerhaft toenen.                                                       */
  pinMode(PIN_BUZZER, OUTPUT);
  digitalWrite(PIN_BUZZER, LOW);

  Serial.begin(115200, SERIAL_8N1, SERIAL_TX_ONLY);
  delay(200);
  Serial.println(F("\n\nAlarmanlage Hauptknoten startet"));

  /* Der Hauptknoten braucht kein WLAN. Der Funkteil wird abgeschaltet, das
     spart rund 70 mA und haelt den Prozessor frei von Funk-Interrupts, die
     die Laufzeitmessung stoeren koennten. persistent(false) verhindert
     zusaetzlich, dass bei jedem Start unnoetig in den Flash geschrieben
     wird - der hat nur eine begrenzte Zahl Schreibzyklen.                   */
  WiFi.persistent(false);
  WiFi.mode(WIFI_OFF);
  WiFi.forceSleepBegin();
  delay(1);

  camLink.begin(9600, SWSERIAL_8N1, PIN_LINK_RX, PIN_LINK_TX, false);

  i2cStarten();

  // Ausgangszustand des zweiten Expanders: alle Pins Eingang
  ioZustand = 0xFF;
  ioSchreiben();

  keypad.begin();
  keypad.setDebounceTime(30);        // mechanisches Prellen ausblenden

  pinMode(PIN_TRIG, OUTPUT);
  digitalWrite(PIN_TRIG, LOW);
  for (uint8_t i = 0; i < 4; i++) pinMode(PIN_ECHO[i], INPUT);

  grundlinieMessen();

  eingabeLoeschen();
  zustandSeit = millis();
  zustandSenden();
  Serial.println(F(">> SCHARF"));
  Serial.println(F("Bereit - PIN eingeben, mit # bestaetigen"));
}

/* ---------------------------------------------------------------------------
   HAUPTSCHLEIFE

   Die Schleife ist durchgaengig nicht blockierend aufgebaut: kein delay(),
   keine Warteschleife. Jede Teilaufgabe prueft anhand von millis(), ob sie
   an der Reihe ist, und kehrt sonst sofort zurueck (kooperatives
   Multitasking). Nur so koennen Messung, Tastenfeld, serielle Verbindung
   und Tonausgabe scheinbar gleichzeitig laufen.

   Einzige Ausnahme ist pulseIn() in messen(), das prinzipbedingt auf das
   Echo warten muss. Die Wartezeit ist ueber ECHO_TIMEOUT_US auf 12 ms
   begrenzt.
   --------------------------------------------------------------------------- */

void loop() {
  unsigned long jetzt = millis();

  // --- Sensorik: reihum einen Sensor messen und plausibilisieren -----------
  if (jetzt - letzteMessung >= MESS_INTERVALL_MS) {
    letzteMessung = jetzt;
    sensorAuswerten(aktuellerSensor, messen(aktuellerSensor));
    aktuellerSensor = (aktuellerSensor + 1) % 4;
  }

  keypadBedienen();
  linkBedienen();

  // --- Innentaster am zweiten Expander -------------------------------------
  /* Abgefragt wird alle 20 ms, ausgewertet wird die Flanke: nur der Wechsel
     von nicht gedrueckt nach gedrueckt loest aus. Ohne Flankenauswertung
     wuerde ein gehaltener Taster dauernd ausloesen. Die zusaetzliche Sperre
     von 300 ms faengt mechanisches Prellen ab.                              */
  static unsigned long letzteIoAbfrage = 0;
  static bool          tasterVorher    = false;
  static unsigned long tasterSperre    = 0;
  if (jetzt - letzteIoAbfrage >= 20) {
    letzteIoAbfrage = jetzt;
    bool tasterJetzt = !(ioLesen() & (1 << P_TASTER));   // aktiv LOW
    if (tasterJetzt && !tasterVorher && jetzt - tasterSperre > 300) {
      tasterSperre = jetzt;
      Serial.println(F("Innentaster gedrueckt"));
      setzeZustand(FREI);
      tonOk();
    }
    tasterVorher = tasterJetzt;
  }

  // --- Lebenszeichen an den Kameraknoten -----------------------------------
  static unsigned long letzteZustandsMeldung = 0;
  if (jetzt - letzteZustandsMeldung >= ZUSTAND_INTERVALL_MS) {
    letzteZustandsMeldung = jetzt;
    zustandSenden();
  }

  // --- Zustandsautomat ------------------------------------------------------
  bool belegtJetzt = durchgangBelegt();

  switch (zustand) {

    case SCHARF:
      // Ueberwachung aktiv. Jede Belegung des Durchgangs loest Alarm aus.
      if (!melodieLaeuft) tonAus();
      if (belegtJetzt) {
        setzeZustand(ALARM);
      } else if (uint8_t s = sabotierterSensor()) {
        Serial.printf("SABOTAGE: Sensor %d liefert seit %lu ms kein Echo\n",
                      s, SABOTAGE_MS);
        setzeZustand(ALARM);
      }
      break;

    case FREI:
      /* Freigegeben. Das langsame Piepen erinnert daran, dass die Anlage
         gerade nicht ueberwacht.
         Die Anlage schaerft sich auf zwei Wegen selbst wieder:
         - jemand ist durchgegangen und der Durchgang ist seit
           DURCHGANG_ENDE_MS wieder frei
         - die Freigabe wurde FREIGABE_MS lang nicht genutzt
         Der zweite Fall verhindert, dass eine vergessene Freigabe die
         Anlage dauerhaft abschaltet.                                        */
      if (!melodieLaeuft) piepMuster(120, 900);

      if (belegtJetzt) {
        durchgangBegonnen = true;
        freiSeit = jetzt;
      } else if (durchgangBegonnen && jetzt - freiSeit >= DURCHGANG_ENDE_MS) {
        Serial.println(F("Durchgang beendet"));
        setzeZustand(SCHARF);
      }

      if (zustand == FREI && jetzt - zustandSeit >= FREIGABE_MS) {
        Serial.println(F("Freigabe abgelaufen"));
        setzeZustand(SCHARF);
      }
      break;

    case ALARM:
      /* Der Alarm laeuft so lange, bis jemand freigibt: richtige PIN am
         Tastenfeld, Innentaster oder Freigabe aus dem Dashboard. Ein
         Zeitlimit gibt es bewusst nicht - wer den Durchgang unerlaubt
         benutzt hat, soll den Alarm nicht einfach aussitzen koennen.
         Die Freigabe fuehrt direkt nach FREI (siehe setzeZustand-Aufrufe
         in keypadBedienen(), linkZeileAuswerten() und beim Innentaster).    */
      if (!melodieLaeuft) piepMuster(150, 150);
      break;
  }

  melodieBedienen();
}
