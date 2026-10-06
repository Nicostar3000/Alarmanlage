/*
  Alarmanlage - Hauptknoten
  Board in der IDE: "NodeMCU 1.0 (ESP-12E Module)"

  ESP8266 mit
    - 4x HC-SR04 direkt am Chip (Echo jeweils ueber Spannungsteiler)
    - PCF8574 #1 (0x20): 4x4-Tastenfeld
    - PCF8574 #2 (0x21): P1 Innentaster (P0 frei lassen, dient als Pruefbit)
    - Aktiver Buzzer direkt an NodeMCU: 3V3, GND, S an RX (GPIO3)
    - Kabelverbindung zum ESP32-CAM ueber D3/D4

  Die komplette Alarmlogik liegt hier. Der ESP32-CAM ist nur Komfort -
  faellt er aus, ueberwacht und alarmiert die Anlage unveraendert weiter.

  Zustaende:
    SCHARF - Sensoren ueberwachen, Ausloesen = Alarm. Liefert ein Sensor
             3 s (STOERUNG_MS) lang kein Echo - abgedeckt, abgesteckt -,
             gibt es ebenfalls Alarm, einmal pro Stoerung. Sensoren, die
             schon beim Start kein Echo hatten, werden nicht ueberwacht.
    FREI   - Durchgang freigegeben. Loest mindestens 5 s (FREIGABE_MS) lang
             NIE aus, egal was die Sensoren sehen. Danach wird scharf
             geschaltet, sobald der Durchgang 2 s (FREI_RUHE_MS) am Stueck
             leer ist - spaetestens aber nach 20 s (FREIGABE_MAX_MS).
             Eine erneute Freigabe waehrend FREI startet die Zeit von vorn.
             Waehrend der gesamten Freigabe leiser Dauerton.
    ALARM  - schnelles Piepen, laeuft nach 15 s (ALARM_MS) aus

  Bedienung am Tastenfeld:
    Ziffern, dann #   -> pruefen
    *                 -> Eingabe loeschen
    5 s ohne Taste    -> Eingabe verfaellt

  Verbindung zum ESP32-CAM (drei Draehte):
    ESP8266 D4 (GPIO2, TX)  --> ESP32-CAM GPIO13 (RX)
    ESP8266 D3 (GPIO0, RX)  <-- ESP32-CAM GPIO14 (TX)
    GND                     --- GND

  Protokoll (Textzeilen, 9600 Baud):
    ESP8266 -> CAM : Z:0 / Z:1 / Z:2   Zustand, alle 2 s und bei jeder Aenderung
    CAM -> ESP8266 : FREI              Freigabe aus dem Dashboard
                     KLINGEL           Klingelknopf wurde gedrueckt
                     IP:x.x.x.x        Adresse des Dashboards

  Benoetigte Bibliotheken (Bibliotheksverwalter):
    - Keypad      (Mark Stanley, Alexander Brevig)
    - Keypad_I2C  (Joe Young)
  SoftwareSerial und ESP8266WiFi sind im ESP8266-Boardpaket enthalten.

  Der Sketch setzt einen AKTIVEN Buzzer mit S/+/- voraus (z. B. KY-012).
  S = HIGH -> Ton an, S = LOW -> Ton aus. Falls das Modul andersrum
  reagiert, in tonAn()/tonAus() einfach HIGH und LOW vertauschen.

  WICHTIG beim Flashen: Der Buzzer-S-Draht (RX) und der Board-Link-Draht
  an D3 muessen vor jedem Upload abgesteckt werden, sonst schlaegt der
  Upload fehl (beide Pins werden vom Programmer benutzt).
*/

#include <ESP8266WiFi.h>
#include <Wire.h>
#include <Keypad_I2C.h>
#include <Keypad.h>
#include <SoftwareSerial.h>

// ---------- Anpassen ----------
const char PIN_CODE[] = "1234";                  // deine PIN
const int  SCHWELLE_CM = 15;                     // so viel naeher als die Grundlinie = belegt
const uint8_t TREFFER_NOETIG = 2;                // so viele Messungen in Folge naeher = belegt (filtert Ausreisser)
const unsigned long FREIGABE_MS        = 5000;   // FREI haelt MINDESTENS so lange, egal ob sich was bewegt
const unsigned long FREI_RUHE_MS       = 2000;   // danach scharf, sobald der Durchgang so lange am Stueck leer ist
const unsigned long FREIGABE_MAX_MS    = 20000;  // spaetestens danach wird scharf geschaltet, auch wenn noch belegt
const int           BUZZER_LEISE_PWM   = 80;     // Lautstaerke des Dauertons bei FREI, 0-1023 (kleiner = leiser)
const unsigned long ALARM_MS          = 15000;  // Alarm laeuft nach 15 s aus
const unsigned long STOERUNG_MS        = 3000;   // so lange kein Echo = Sensor abgedeckt oder abgesteckt -> Alarm
const unsigned long EINGABE_TIMEOUT_MS = 5000;   // angefangene PIN verfaellt
const uint8_t       MAX_FEHLVERSUCHE   = 5;
const unsigned long SPERRE_MS          = 60000;  // Sperre nach zu vielen Fehlversuchen
// ------------------------------

const unsigned long MESS_INTERVALL_MS    = 60;    // alle 60 ms werden alle vier Sensoren gemessen (HC-SR04 brauchen mind. 60 ms Pause)
const unsigned long ECHO_TIMEOUT_US      = 25000; // laenger wartet keine Messung auf ihr Echo (ca. 4 m)
const unsigned long ZUSTAND_INTERVALL_MS = 2000;  // Lebenszeichen an die Kamera

// I2C-Adressen der Portexpander
const uint8_t ADR_KEYPAD = 0x20;   // Expander #1: alle drei Kappen auf der "-"-Seite
const uint8_t ADR_IO     = 0x21;   // Expander #2: A0-Kappe auf der "+"-Seite

// Pins am ESP
const uint8_t PIN_SDA  = 5;    // D1
const uint8_t PIN_SCL  = 4;    // D2
const uint8_t PIN_TRIG = 15;   // D8, gemeinsam fuer alle vier Sensoren
const uint8_t PIN_ECHO[4] = { 14, 12, 13, 16 };  // D5, D6, D7, D0
const uint8_t PIN_LINK_RX = 0; // D3, vom ESP32-CAM
const uint8_t PIN_LINK_TX = 2; // D4, zum ESP32-CAM
const uint8_t PIN_BUZZER  = 3; // RX, direkt am aktiven Buzzer (S-Pin)

// Zu BUZZER_LEISE_PWM: Der leise Ton entsteht per PWM. Der Bereich 0-1023 wird
// in setup() fest eingestellt - ab ESP8266-Core 3.0 waere er sonst 0-255. Je
// nach Buzzer-Modul klingt ein sehr kleiner Wert nur noch nach Klicken oder
// Knarzen - dann den Wert wieder etwas erhoehen.

// Pins am zweiten Portexpander
const uint8_t P_TASTER = 1;    // P1, Innentaster gegen Masse
const uint8_t P_PRUEF  = 0;    // P0, unbenutzt - liest immer HIGH, dient als Pruefbit (nichts anschliessen!)

SoftwareSerial camLink;

// ---------- Tastenfeld ----------
const byte ZEILEN  = 4;
const byte SPALTEN = 4;

char tasten[ZEILEN][SPALTEN] = {
  { '1', '2', '3', 'A' },
  { '4', '5', '6', 'B' },
  { '7', '8', '9', 'C' },
  { '*', '0', '#', 'D' }
};

// Nummern der Expander-Pins, nicht der ESP-Pins
byte zeilenPins[ZEILEN]   = { 0, 1, 2, 3 };   // P0..P3
byte spaltenPins[SPALTEN] = { 4, 5, 6, 7 };   // P4..P7

Keypad_I2C keypad(makeKeymap(tasten), zeilenPins, spaltenPins,
                  ZEILEN, SPALTEN, ADR_KEYPAD, PCF8574);

// ---------- Zustand ----------
enum Zustand { SCHARF, FREI, ALARM };
Zustand zustand = SCHARF;

int     grundlinie[4];
uint8_t treffer[4] = { 0, 0, 0, 0 };            // Messungen in Folge, die naeher als die Grundlinie waren
bool    belegt[4]  = { false, false, false, false };

// Ueberwachung der Sensoren selbst. Ein Sensor ohne Echo galt frueher einfach
// als "frei" - abgedeckt oder abgesteckt fiel er nicht auf.
bool          vorhanden[4]        = { false, false, false, false };  // hatte beim Start ein Echo
unsigned long letztesEcho[4]      = { 0, 0, 0, 0 };
bool          stoerung[4]         = { false, false, false, false };  // seit STOERUNG_MS kein Echo
bool          stoerungGemeldet[4] = { false, false, false, false };  // Alarm dafuer schon ausgeloest

unsigned long letzteMessung     = 0;
unsigned long zustandSeit       = 0;
unsigned long letzteBelegung    = 0;   // wann der Durchgang zuletzt belegt war (fuer das Ende von FREI)

char          eingabe[9];
uint8_t       eingabeLaenge = 0;
unsigned long letzteTaste   = 0;
uint8_t       fehlversuche  = 0;
bool          gesperrt      = false;
unsigned long gesperrtSeit  = 0;

String linkPuffer  = "";
String dashboardIp = "";

// Merker fuer die Ausgaenge des zweiten Expanders.
// Bit = 1 heisst HIGH bzw. Eingang, Bit = 0 heisst nach Masse gezogen.
uint8_t ioZustand = 0xFF;

bool          buzzerAn      = false;
unsigned long buzzerWechsel = 0;

// Kleine Tonfolge, die im Hintergrund abgespielt wird
struct TonSchritt { uint16_t anMs; uint16_t ausMs; };
TonSchritt    melodie[6];
uint8_t       melodieLaenge  = 0;
uint8_t       melodieIndex   = 0;
bool          melodieLaeuft  = false;
unsigned long melodieWechsel = 0;
bool          melodiePhaseAn = false;

// ---------- I2C und Portexpander ----------
bool i2cGeraetDa(uint8_t adr) {
  Wire.beginTransmission(adr);
  return Wire.endTransmission() == 0;
}

void i2cStarten() {
  Wire.begin(PIN_SDA, PIN_SCL);
  Wire.setClock(100000);

  // Antwortet keiner, sind SDA und SCL vielleicht vertauscht gesteckt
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
  Serial.printf("Expander Tastenfeld      (0x%02X): %s\n", ADR_KEYPAD, keypadDa ? "ok" : "FEHLT");
  Serial.printf("Expander Taster          (0x%02X): %s\n", ADR_IO, ioDa ? "ok" : "FEHLT");

  if (keypadDa && ioDa) return;

  if (anzahl == 0) {
    Serial.println(F("  -> Kein Expander antwortet: VCC (3V3), GND, SDA (D1) und SCL (D2) pruefen."));
  } else if (keypadDa && anzahl == 1) {
    Serial.println(F("  -> Wahrscheinlich haben beide Expander dieselbe Adresse."));
    Serial.println(F("     Beim zweiten die A0-Kappe von der '-'-Seite auf die '+'-Seite umsetzen."));
  } else {
    Serial.println(F("  -> Die Expander antworten unter anderen Adressen als eingestellt."));
    Serial.println(F("     Die oben gefundenen Werte bei ADR_KEYPAD und ADR_IO eintragen."));
  }
}

void ioSchreiben() {
  Wire.beginTransmission(ADR_IO);
  Wire.write(ioZustand);
  Wire.endTransmission();
}

uint8_t ioLesen() {
  Wire.requestFrom(ADR_IO, (uint8_t)1);
  if (Wire.available()) return Wire.read();
  return 0xFF;
}

// ---------- Buzzer ----------
// Buzzer haengt direkt am NodeMCU: 3V3, GND, S an RX (GPIO3).
// S = HIGH -> Ton an, S = LOW -> Ton aus (bei umgekehrter Reaktion
// hier einfach HIGH/LOW tauschen).
void tonAn() {
  if (buzzerAn) return;
  digitalWrite(PIN_BUZZER, HIGH);
  buzzerAn = true;
}

// Durchgehender, per PWM abgeschwaechter Ton (fuer die Freigabe-Anzeige).
void tonAnLeise() {
  if (buzzerAn) return;
  analogWrite(PIN_BUZZER, BUZZER_LEISE_PWM);
  buzzerAn = true;
}

void tonAus() {
  if (!buzzerAn) return;
  digitalWrite(PIN_BUZZER, LOW);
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
  buzzerAn = false;   // sicherstellen, dass tonAn() wirklich schaltet
  tonAn();
}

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

// Dauermuster fuer FREI und ALARM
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

void tonTastendruck() { static const TonSchritt m[] = { {40, 0} };                           melodieStarten(m, 1); }
void tonOk()          { static const TonSchritt m[] = { {80, 60}, {80, 60}, {200, 0} };      melodieStarten(m, 3); }
void tonFehler()      { static const TonSchritt m[] = { {300, 120}, {300, 0} };              melodieStarten(m, 2); }
void tonKlingel()     { static const TonSchritt m[] = { {200, 150}, {200, 150}, {200, 0} };  melodieStarten(m, 3); }

// ---------- Ultraschall ----------
// Der Trigger ist gemeinsam, ein Puls startet also alle vier Sensoren auf
// einmal. Deshalb werden auch alle vier Echos gleichzeitig ausgemessen -
// mit pulseIn() ginge nur eins pro Messung, und jeder Sensor kaeme nur bei
// jeder vierten Messung dran. Wer zuegig durchging, war dann schon wieder
// weg, bevor derselbe Sensor zweimal in Folge (TREFFER_NOETIG) anschlug.
// Ergebnis in cm, -1 heisst kein Echo.
void alleMessen(int abstand[4]) {
  // Pro Sensor: 0 = alter Puls laeuft noch, warten auf LOW
  //             1 = warten auf Pulsbeginn
  //             2 = Puls laeuft
  //             3 = fertig
  uint8_t       phase[4];
  unsigned long beginn[4] = { 0, 0, 0, 0 };
  uint8_t       offen = 4;

  for (uint8_t i = 0; i < 4; i++) {
    abstand[i] = -1;
    phase[i]   = digitalRead(PIN_ECHO[i]) ? 0 : 1;
  }

  digitalWrite(PIN_TRIG, LOW);
  delayMicroseconds(3);
  digitalWrite(PIN_TRIG, HIGH);
  delayMicroseconds(10);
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
            abstand[i] = (int)((t - beginn[i]) / 58);   // Mikrosekunden -> cm
            phase[i] = 3;
            offen--;
          }
          break;
      }
    }
  }
}

void grundlinieMessen() {
  Serial.println(F("Grundlinie wird gemessen - Durchgang bitte frei halten."));
  long summe[4]   = { 0, 0, 0, 0 };
  int  gueltig[4] = { 0, 0, 0, 0 };
  for (uint8_t n = 0; n < 10; n++) {
    int d[4];
    alleMessen(d);
    for (uint8_t i = 0; i < 4; i++) {
      if (d[i] > 2 && d[i] < 400) { summe[i] += d[i]; gueltig[i]++; }
    }
    delay(MESS_INTERVALL_MS);
  }
  for (uint8_t i = 0; i < 4; i++) {
    vorhanden[i]   = (gueltig[i] > 0);
    grundlinie[i]  = vorhanden[i] ? (int)(summe[i] / gueltig[i]) : 0;
    letztesEcho[i] = millis();
    if (vorhanden[i]) {
      Serial.printf("Sensor %d: Grundlinie %d cm\n", i + 1, grundlinie[i]);
    } else {
      Serial.printf("Sensor %d: KEIN ECHO - wird NICHT ueberwacht. Verkabelung pruefen (5 V, GND, Trig D8, Echo ueber Teiler), dann Reset\n", i + 1);
    }
  }
}

bool durchgangBelegt() {
  for (uint8_t i = 0; i < 4; i++) if (belegt[i]) return true;
  return false;
}

// true, wenn ein Sensor gestoert ist, fuer den noch kein Alarm ausgeloest
// wurde. Diese Stoerungen gelten danach als gemeldet: pro Stoerung genau ein
// Alarm, ein kaputter Sensor laesst die Anlage also nicht endlos heulen.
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

// ---------- Verbindung zum ESP32-CAM ----------
void zustandSenden() {
  camLink.print("Z:");
  camLink.println((int)zustand);
}

// Wie lange der aktuelle Zustand schon anhaelt. Bewusst mit frischem millis()
// statt mit dem "jetzt" vom Anfang von loop(): Wechselt der Zustand erst mitten
// in loop() (PIN, Taster, Dashboard), liegt zustandSeit NACH diesem "jetzt".
// "jetzt - zustandSeit" liefe dann unter null, ergaebe als unsigned eine
// riesige Zahl, und jede Frist galt sofort als abgelaufen - FREI sprang so
// direkt wieder auf SCHARF.
unsigned long imZustandSeit() {
  return millis() - zustandSeit;
}

void setzeZustand(Zustand neu) {
  if (zustand == neu) return;
  zustand           = neu;
  zustandSeit       = millis();
  letzteBelegung    = zustandSeit;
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

// Freigabe per PIN, Innentaster oder Dashboard. Kommt sie waehrend FREI,
// beginnt die Freigabezeit von vorn.
void freigeben() {
  if (zustand == FREI) {
    zustandSeit    = millis();
    letzteBelegung = zustandSeit;
    Serial.println(F(">> FREI (neu gestartet)"));
  } else {
    setzeZustand(FREI);
  }
  tonOk();
}

void linkZeileAuswerten(const String &zeile) {
  if (zeile == "FREI") {
    Serial.println(F("Freigabe vom Dashboard"));
    freigeben();
  } else if (zeile == "KLINGEL") {
    Serial.println(F("Es hat geklingelt"));
    if (zustand != ALARM) tonKlingel();
  } else if (zeile.startsWith("IP:")) {
    String ip = zeile.substring(3);
    if (ip != dashboardIp) {
      dashboardIp = ip;
      Serial.print(F("Kamera-Dashboard: http://"));
      Serial.println(ip);
      Serial.println(F("                  oder http://alarmanlage.local"));
    }
  }
}

void linkBedienen() {
  while (camLink.available()) {
    char c = camLink.read();
    if (c == '\n') {
      linkPuffer.trim();
      if (linkPuffer.length()) linkZeileAuswerten(linkPuffer);
      linkPuffer = "";
    } else if (c != '\r' && linkPuffer.length() < 40) {
      linkPuffer += c;
    }
  }
}

// ---------- Tastenfeld ----------
void eingabeLoeschen() {
  eingabeLaenge = 0;
  eingabe[0] = '\0';
}

void keypadBedienen() {
  unsigned long jetzt = millis();

  if (eingabeLaenge > 0 && jetzt - letzteTaste > EINGABE_TIMEOUT_MS) {
    eingabeLoeschen();
    Serial.println(F("Eingabe verworfen (Timeout)"));
  }

  char taste = keypad.getKey();
  if (!taste) return;

  // Nicht ueber einen Endzeitpunkt pruefen: Ein Vergleich mit dem Startwert 0
  // kippt, sobald millis() nach ca. 24,8 Tagen ueber 2^31 steigt - dann galt
  // das Tastenfeld fuer weitere 24,8 Tage als gesperrt.
  if (gesperrt && jetzt - gesperrtSeit < SPERRE_MS) {
    Serial.println(F("Tastenfeld gesperrt"));
    tonFehler();
    return;
  }
  gesperrt = false;

  letzteTaste = jetzt;

  if (taste == '*') {
    eingabeLoeschen();
    tonTastendruck();
    Serial.println(F("Eingabe geloescht"));
    return;
  }

  if (taste == '#') {
    if (strcmp(eingabe, PIN_CODE) == 0) {
      Serial.println(F("PIN richtig - Freigabe"));
      fehlversuche = 0;
      eingabeLoeschen();
      freigeben();
    } else {
      fehlversuche++;
      Serial.printf("PIN falsch (%d von %d)\n", fehlversuche, MAX_FEHLVERSUCHE);
      eingabeLoeschen();
      tonFehler();
      if (fehlversuche >= MAX_FEHLVERSUCHE) {
        gesperrt     = true;
        gesperrtSeit = jetzt;
        fehlversuche = 0;
        Serial.println(F("Zu viele Fehlversuche - Tastenfeld 60 s gesperrt"));
      }
    }
    return;
  }

  tonTastendruck();
  if (eingabeLaenge < sizeof(eingabe) - 1) {
    eingabe[eingabeLaenge++] = taste;
    eingabe[eingabeLaenge] = '\0';
  } else {
    eingabeLoeschen();
    tonFehler();
  }
}

// ---------- Setup ----------
void setup() {
  // Buzzer zuerst ausschalten. Serial nur zum Senden oeffnen: Mit normalem
  // Serial.begin() gehoert der RX-Pin dem UART, der USB-Wandler zieht ihn auf
  // HIGH, und der Buzzer wuerde bei jedem Start losheulen.
  pinMode(PIN_BUZZER, OUTPUT);
  digitalWrite(PIN_BUZZER, LOW);
  analogWriteRange(1023);   // fester PWM-Bereich fuer BUZZER_LEISE_PWM, egal welche Core-Version

  Serial.begin(115200, SERIAL_8N1, SERIAL_TX_ONLY);
  delay(200);
  Serial.println(F("\n\nAlarmanlage startet"));

  // WLAN wird am Hauptknoten nicht gebraucht - aus spart Strom
  WiFi.persistent(false);
  WiFi.mode(WIFI_OFF);
  WiFi.forceSleepBegin();
  delay(1);

  camLink.begin(9600, SWSERIAL_8N1, PIN_LINK_RX, PIN_LINK_TX, false);

  i2cStarten();

  // Zweiter Expander: nur noch Innentaster (P1) als Eingang
  ioZustand = 0xFF;
  ioSchreiben();

  keypad.begin();
  keypad.setDebounceTime(30);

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

// ---------- Loop ----------
void loop() {
  unsigned long jetzt = millis();

  // Alle vier Sensoren auf einmal messen. Ein einzelner Ausreisser loest
  // nichts aus, erst TREFFER_NOETIG Messungen in Folge.
  if (jetzt - letzteMessung >= MESS_INTERVALL_MS) {
    letzteMessung = jetzt;
    int d[4];
    alleMessen(d);
    for (uint8_t i = 0; i < 4; i++) {
      if (!vorhanden[i]) continue;   // hatte schon beim Start kein Echo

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
      else if (treffer[i] < 255) treffer[i]++;
      belegt[i] = (treffer[i] >= TREFFER_NOETIG);
    }
  }

  keypadBedienen();
  linkBedienen();

  // Innentaster am zweiten Expander, alle 20 ms abfragen. Der Taster gibt
  // die Anlage frei - ein verfaelschter Lesewert darf das nicht:
  //  - P0 ist unbenutzt und liest immer HIGH. Ist es LOW (z. B. 0x00 bei
  //    einer gestoerten Abfrage), wird der Wert verworfen.
  //  - Der Taster muss bei zwei Abfragen in Folge gedrueckt sein.
  static unsigned long letzteIoAbfrage = 0;
  static uint8_t       tasterGedrueckt = 0;   // Abfragen in Folge mit gedruecktem Taster
  if (jetzt - letzteIoAbfrage >= 20) {
    letzteIoAbfrage = jetzt;
    uint8_t io = ioLesen();
    if (io & (1 << P_PRUEF)) {
      if (io & (1 << P_TASTER)) {
        tasterGedrueckt = 0;
      } else if (tasterGedrueckt < 2 && ++tasterGedrueckt == 2) {
        Serial.println(F("Innentaster gedrueckt"));
        freigeben();
      }
    }
  }

  // Lebenszeichen an die Kamera
  static unsigned long letzteZustandsMeldung = 0;
  if (jetzt - letzteZustandsMeldung >= ZUSTAND_INTERVALL_MS) {
    letzteZustandsMeldung = jetzt;
    zustandSenden();
  }

  bool belegtJetzt = durchgangBelegt();
  if (belegtJetzt) letzteBelegung = millis();

  // Zeiten im Zustand nur ueber imZustandSeit() messen, nie ueber "jetzt" -
  // Begruendung siehe dort.
  switch (zustand) {

    case SCHARF:
      if (!melodieLaeuft) tonAus();
      if (belegtJetzt) {
        setzeZustand(ALARM);
      } else if (neueStoerung()) {
        Serial.println(F("Alarm wegen Sensorstoerung"));
        setzeZustand(ALARM);
      }
      break;

    case FREI: {
      // FREI haelt MINDESTENS FREIGABE_MS, egal was die Sensoren sehen -
      // die Anlage darf waehrend der Freigabe unter keinen Umstaenden ausloesen.
      unsigned long seit = imZustandSeit();
      if (!melodieLaeuft) tonAnLeise();  // leiser Dauerton, solange FREI gilt
      if (seit >= FREIGABE_MAX_MS) {
        // Sicherheitsnetz: spaetestens jetzt scharf, auch wenn noch jemand drinsteht
        Serial.println(F("Freigabe abgelaufen (Hoechstdauer)"));
        setzeZustand(SCHARF);
      } else if (seit >= FREIGABE_MS && millis() - letzteBelegung >= FREI_RUHE_MS) {
        // Nach der Mindestzeit erst scharf schalten, wenn der Durchgang eine
        // Weile leer ist - sonst schlaegt der Sensor sofort beim Umschalten an.
        Serial.println(F("Freigabe abgelaufen"));
        setzeZustand(SCHARF);
      }
      break;
    }

    case ALARM:
      if (!melodieLaeuft) piepMuster(150, 150);
      if (imZustandSeit() >= ALARM_MS) setzeZustand(SCHARF);
      break;
  }

  melodieBedienen();
}
