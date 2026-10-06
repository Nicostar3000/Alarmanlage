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
    FREI   - Durchgang freigegeben. Loest mindestens 5 s (Freigabe-
             Mindestdauer) lang NIE aus, egal was die Sensoren sehen. Danach
             wird scharf geschaltet, sobald der Durchgang 2 s (FREI_RUHE_MS)
             am Stueck leer ist - spaetestens aber nach 20 s (Hoechstdauer).
             Waehrend der Freigabe tickt der Buzzer leise.
    ALARM  - schnelles Piepen, laeuft nach 15 s (Alarmdauer) aus

  PIN, Freigabe-Mindest- und -Hoechstdauer und Alarmdauer lassen sich im
  Dashboard aendern und stehen dann im Flash. Die Werte unten im Sketch sind
  nur die Startwerte. Innentaster beim Einschalten gedrueckt halten setzt
  alles auf diese Startwerte zurueck - etwa wenn die PIN vergessen ist.

  Freigabe (PIN + #, Innentaster oder Dashboard):
    aus SCHARF -> FREI
    aus FREI   -> FREI, die Freigabezeit beginnt von vorn
    aus ALARM  -> nur Alarm aus, die Anlage bleibt SCHARF. Erst die naechste
                  Freigabe gibt den Durchgang frei. Steht noch jemand im
                  Durchgang, loest die Anlage erst wieder aus, nachdem er
                  einmal 2 s frei war.

  Bedienung am Tastenfeld:
    Ziffern, dann #   -> pruefen
    *                 -> Eingabe loeschen
    5 s ohne Taste    -> Eingabe verfaellt
    5x falsche PIN    -> Tastenfeld 60 s gesperrt

  Verbindung zum ESP32-CAM (drei Draehte):
    ESP8266 D4 (GPIO2, TX)  --> ESP32-CAM GPIO13 (RX)
    ESP8266 D3 (GPIO0, RX)  <-- ESP32-CAM GPIO14 (TX)
    GND                     --- GND

  Protokoll (Textzeilen, 9600 Baud):
    ESP8266 -> CAM : Z:0 / Z:1 / Z:2   Zustand, alle 2 s und bei jeder Aenderung
                     E:min,max,alarm   Freigabe- und Alarmzeiten in Sekunden
                     PIN:OK            neue PIN gespeichert
                     PIN:FEHLER        neue PIN abgelehnt
    CAM -> ESP8266 : FREI              Freigabe aus dem Dashboard
                     KLINGEL           Klingelknopf wurde gedrueckt
                     IP:x.x.x.x        Adresse des Dashboards
                     EINST?            bitte Zeiten melden (Antwort E:...)
                     ZEITEN:min,max,alarm   neue Zeiten (Antwort E:...)
                     PIN:xxxx          neue PIN, 4-8 Zeichen aus 0-9 und A-D

  Benoetigte Bibliotheken (Bibliotheksverwalter):
    - Keypad      (Mark Stanley, Alexander Brevig)
    - Keypad_I2C  (Joe Young)
  SoftwareSerial und ESP8266WiFi sind im ESP8266-Boardpaket enthalten.

  Buzzer: Der Sketch setzt einen AKTIVEN Buzzer mit S/+/- voraus (z. B.
  KY-012), S = HIGH -> Ton an. Fuer einen passiven Buzzer PASSIV_HZ setzen.
  Das Ding-Dong der Klingel spielt zwei Tonhoehen per tone(). Auf einem
  aktiven Buzzer klingt das etwas rau, auf einem passiven sauber. Klingt es
  zu schraeg: KLINGEL_DING_HZ und KLINGEL_DONG_HZ auf 0 setzen, dann bleibt
  der Rhythmus "kurz - lang" ohne Tonhoehe.

  WICHTIG beim Flashen: Der Buzzer-S-Draht (RX) und der Board-Link-Draht
  an D3 muessen vor jedem Upload abgesteckt werden, sonst schlaegt der
  Upload fehl (beide Pins werden vom Programmer benutzt).
*/

#include <ESP8266WiFi.h>
#include <Wire.h>
#include <Keypad_I2C.h>
#include <Keypad.h>
#include <SoftwareSerial.h>
#include <EEPROM.h>

// ---------- Anpassen ----------
// Startwerte. Im Dashboard geaenderte Werte stehen im Flash und gelten dann
// stattdessen - siehe oben.
const char     PIN_START[]    = "1234";   // PIN, 4-8 Zeichen aus 0-9 und A-D
const uint16_t FREIGABE_S     = 5;        // FREI haelt MINDESTENS so lange, egal ob sich was bewegt
const uint16_t FREIGABE_MAX_S = 20;       // spaetestens danach wird scharf geschaltet, auch wenn noch belegt
const uint16_t ALARM_S        = 15;       // so lange laeuft ein Alarm ohne Freigabe

// Erkennung
const int           SCHWELLE_CM        = 15;     // so viel naeher als die Grundlinie = belegt
const uint8_t       TREFFER_NOETIG     = 2;      // so viele Messungen in Folge naeher = belegt (filtert Ausreisser)
const unsigned long STOERUNG_MS        = 3000;   // so lange kein Echo = Sensor abgedeckt oder abgesteckt -> Alarm

// Zeiten
const unsigned long FREI_RUHE_MS       = 2000;   // nach der Mindestdauer scharf, sobald der Durchgang so lange am Stueck leer ist
const unsigned long EINGABE_TIMEOUT_MS = 5000;   // angefangene PIN verfaellt
const uint8_t       MAX_FEHLVERSUCHE   = 5;
const unsigned long SPERRE_MS          = 60000;  // Sperre nach zu vielen Fehlversuchen

// Klaenge
const uint16_t      KLINGEL_DING_HZ    = 659;    // Ding-Dong: hoher Ton (e''), 0 = ohne Tonhoehe
const uint16_t      KLINGEL_DONG_HZ    = 523;    // Ding-Dong: tiefer Ton (c''), 0 = ohne Tonhoehe
const unsigned long FREI_TICK_MS       = 30;     // Freizeichen: so lang ist ein Tick, 0 = Freizeichen aus
const unsigned long FREI_TICK_PAUSE_MS = 1000;   // Freizeichen: Pause zwischen zwei Ticks
const int           BUZZER_LEISE_PWM   = 80;     // Lautstaerke des Ticks, 1-1023 (kleiner = leiser)
const uint16_t      PASSIV_HZ          = 0;      // 0 = aktiver Buzzer; bei passivem Buzzer Tonhoehe, z. B. 2000
// ------------------------------

const unsigned long MESS_INTERVALL_MS    = 60;    // alle 60 ms werden alle vier Sensoren gemessen (HC-SR04 brauchen mind. 60 ms Pause)
const unsigned long ECHO_TIMEOUT_US      = 25000; // laenger wartet keine Messung auf ihr Echo (ca. 4 m)
const unsigned long ZUSTAND_INTERVALL_MS = 2000;  // Lebenszeichen an die Kamera
const unsigned long IO_INTERVALL_MS      = 20;    // so oft wird der Innentaster abgefragt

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
const uint8_t PIN_BUZZER  = 3; // RX, direkt am Buzzer (S-Pin)

// Pins am zweiten Portexpander
const uint8_t P_PRUEF  = 0;    // P0, unbenutzt - liest immer HIGH, dient als Pruefbit (nichts anschliessen!)
const uint8_t P_TASTER = 1;    // P1, Innentaster gegen Masse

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

unsigned long zustandSeit    = 0;
unsigned long letzteBelegung = 0;      // wann der Durchgang zuletzt belegt war
bool          wartenBisFrei  = false;  // nach "Alarm aus": erst wieder ausloesen, wenn der Durchgang frei war

// Einstellungen, die das Dashboard aendern kann. Gelten ab sofort und
// stehen im Flash (EEPROM-Bereich), damit sie einen Neustart ueberleben.
char     pin[9];
uint16_t freigabeS;
uint16_t freigabeMaxS;
uint16_t alarmS;

struct Gespeichert {
  uint32_t kennung;          // passt sie nicht, steht im Flash noch nichts Gueltiges
  char     pin[9];
  uint16_t freigabeS;
  uint16_t freigabeMaxS;
  uint16_t alarmS;
};
const uint32_t KENNUNG = 0xA1A2A301;

// Sensoren
int           grundlinie[4];
uint8_t       treffer[4]          = { 0, 0, 0, 0 };              // Messungen in Folge, die naeher als die Grundlinie waren
bool          belegt[4]           = { false, false, false, false };
bool          vorhanden[4]        = { false, false, false, false };  // hatte beim Start ein Echo
unsigned long letztesEcho[4]      = { 0, 0, 0, 0 };
bool          stoerung[4]         = { false, false, false, false };  // seit STOERUNG_MS kein Echo
bool          stoerungGemeldet[4] = { false, false, false, false };  // Alarm dafuer schon ausgeloest
unsigned long letzteMessung       = 0;

// Tastenfeld
char          eingabe[9];
uint8_t       eingabeLaenge = 0;
unsigned long letzteTaste   = 0;
uint8_t       fehlversuche  = 0;
bool          gesperrt      = false;
unsigned long gesperrtSeit  = 0;

// Innentaster: Abfragen in Folge mit gedruecktem Taster
uint8_t tasterGedrueckt = 0;

// Verbindung zur Kamera
char    linkPuffer[41];
uint8_t linkLaenge      = 0;
char    dashboardIp[16] = "";

// Buzzer. Was gerade am Pin anliegt: BUZZER_STILL, BUZZER_VOLL, BUZZER_LEISE
// oder eine Frequenz in Hz (ab 100).
// Steht hier oben und nicht bei den Buzzer-Funktionen, weil die Arduino-IDE
// Funktionsprototypen vor die erste Funktion setzt - TonSchritt muss dort
// schon bekannt sein.
const uint16_t BUZZER_STILL = 0;
const uint16_t BUZZER_VOLL  = 1;
const uint16_t BUZZER_LEISE = 2;   // per PWM abgeschwaecht

uint16_t      buzzerJetzt   = BUZZER_STILL;
unsigned long buzzerWechsel = 0;   // fuer piepMuster()

// Kurze Tonfolge, die im Hintergrund abgespielt wird und das Muster unterbricht
struct TonSchritt { uint16_t art; uint16_t anMs; uint16_t ausMs; };

TonSchritt    melodie[4];
uint8_t       melodieLaenge  = 0;
uint8_t       melodieIndex   = 0;
bool          melodieLaeuft  = false;
bool          melodiePhaseAn = false;
unsigned long melodieWechsel = 0;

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

void ioSchreiben(uint8_t wert) {
  Wire.beginTransmission(ADR_IO);
  Wire.write(wert);
  Wire.endTransmission();
}

uint8_t ioLesen() {
  Wire.requestFrom(ADR_IO, (uint8_t)1);
  if (Wire.available()) return Wire.read();
  return 0xFF;
}

// ---------- Buzzer ----------
// Geschaltet wird nur bei einer Aenderung.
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
    tone(PIN_BUZZER, art);
  }
  buzzerJetzt = art;
}

// Regelmaessiges Muster fuer FREI (leises Ticken) und ALARM (schnelles Piepen)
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

void tonTastendruck() { static const TonSchritt m[] = { { BUZZER_VOLL, 40, 0 } };                                                melodieStarten(m, 1); }
void tonOk()          { static const TonSchritt m[] = { { BUZZER_VOLL, 80, 60 }, { BUZZER_VOLL, 80, 60 }, { BUZZER_VOLL, 200, 0 } }; melodieStarten(m, 3); }
void tonFehler()      { static const TonSchritt m[] = { { BUZZER_VOLL, 300, 120 }, { BUZZER_VOLL, 300, 0 } };                     melodieStarten(m, 2); }
void tonAlarmAus()    { static const TonSchritt m[] = { { BUZZER_VOLL, 400, 0 } };                                               melodieStarten(m, 1); }

// Ding-Dong: hoher kurzer Ton, dann tiefer langer
void tonKlingel() {
  const TonSchritt m[] = {
    { (uint16_t)(KLINGEL_DING_HZ ? KLINGEL_DING_HZ : BUZZER_VOLL), 350, 60 },
    { (uint16_t)(KLINGEL_DONG_HZ ? KLINGEL_DONG_HZ : BUZZER_VOLL), 700, 0 }
  };
  melodieStarten(m, 2);
}

// ---------- Ultraschall ----------
// Der Trigger ist gemeinsam, ein Puls startet also alle vier Sensoren auf
// einmal. Deshalb werden auch alle vier Echos gleichzeitig ausgemessen -
// mit pulseIn() ginge nur eins pro Messung, jeder Sensor kaeme nur bei jeder
// vierten Messung dran, und wer zuegig durchgeht, waere schon wieder weg,
// bevor derselbe Sensor zweimal in Folge (TREFFER_NOETIG) anschlaegt.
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

// Alle vier Sensoren messen und auswerten. Ein einzelner Ausreisser loest
// nichts aus, erst TREFFER_NOETIG Messungen in Folge. Ein Sensor ohne Echo
// galt frueher einfach als "frei" - jetzt wird er nach STOERUNG_MS gemeldet.
void sensorenMessen(unsigned long jetzt) {
  if (jetzt - letzteMessung < MESS_INTERVALL_MS) return;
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

// ---------- Einstellungen ----------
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

// Uebernimmt neue Zeiten in Sekunden und haelt sie in sinnvollen Grenzen
void zeitenSetzen(unsigned int mind, unsigned int hoechst, unsigned int alarm) {
  if (mind < 1)   mind = 1;
  if (mind > 120) mind = 120;
  unsigned int untergrenze = (mind > 5) ? mind : 5;
  if (hoechst < untergrenze) hoechst = untergrenze;
  if (hoechst > 600)         hoechst = 600;
  if (alarm < 5)   alarm = 5;
  if (alarm > 600) alarm = 600;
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
  EEPROM.commit();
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

// ---------- Zustand ----------
void zustandSenden() {
  camLink.print("Z:");
  camLink.println((int)zustand);
}

// Wie lange der aktuelle Zustand schon anhaelt. Bewusst mit frischem millis()
// statt mit dem "jetzt" vom Anfang von loop(): Wechselt der Zustand erst mitten
// in loop() (PIN, Taster, Dashboard), liegt zustandSeit NACH diesem "jetzt".
// "jetzt - zustandSeit" liefe dann unter null, ergaebe als unsigned eine
// riesige Zahl, und jede Frist galt sofort als abgelaufen.
unsigned long imZustandSeit() {
  return millis() - zustandSeit;
}

void setzeZustand(Zustand neu) {
  if (zustand == neu) return;
  zustand        = neu;
  zustandSeit    = millis();
  letzteBelegung = zustandSeit;
  wartenBisFrei  = false;
  melodieLaeuft  = false;
  buzzer(BUZZER_STILL);
  buzzerWechsel  = millis();
  zustandSenden();

  switch (zustand) {
    case SCHARF: Serial.println(F(">> SCHARF")); break;
    case FREI:   Serial.println(F(">> FREI"));   break;
    case ALARM:  Serial.println(F(">> ALARM"));  break;
  }
}

// Freigabe per PIN, Innentaster oder Dashboard
void freigeben() {
  if (zustand == ALARM) {
    // Erst nur den Alarm ausschalten - die naechste Freigabe gibt frei. Steht
    // noch jemand im Durchgang, wuerde SCHARF sonst sofort wieder ausloesen.
    setzeZustand(SCHARF);
    wartenBisFrei = true;
    Serial.println(F("Alarm ausgeschaltet - erneute Freigabe gibt den Durchgang frei"));
    tonAlarmAus();
    return;
  }
  if (zustand == FREI) {
    zustandSeit    = millis();
    letzteBelegung = zustandSeit;
    Serial.println(F(">> FREI (neu gestartet)"));
  } else {
    setzeZustand(FREI);
  }
  tonOk();
}

void zustandBedienen() {
  bool belegtJetzt = durchgangBelegt();
  if (belegtJetzt) letzteBelegung = millis();

  // Zeiten im Zustand nur ueber imZustandSeit() messen, nie ueber "jetzt" -
  // Begruendung siehe dort.
  switch (zustand) {

    case SCHARF:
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
      // FREI haelt MINDESTENS freigabeS, egal was die Sensoren sehen -
      // die Anlage darf waehrend der Freigabe unter keinen Umstaenden ausloesen.
      unsigned long seit = imZustandSeit();
      if (!melodieLaeuft) {
        if (FREI_TICK_MS > 0) piepMuster(BUZZER_LEISE, FREI_TICK_MS, FREI_TICK_PAUSE_MS);
        else                  buzzer(BUZZER_STILL);
      }
      if (seit >= freigabeMaxS * 1000UL) {
        // Sicherheitsnetz: spaetestens jetzt scharf, auch wenn noch jemand drinsteht
        Serial.println(F("Freigabe abgelaufen (Hoechstdauer)"));
        setzeZustand(SCHARF);
      } else if (seit >= freigabeS * 1000UL && millis() - letzteBelegung >= FREI_RUHE_MS) {
        // Nach der Mindestzeit erst scharf schalten, wenn der Durchgang eine
        // Weile leer ist - sonst schlaegt der Sensor sofort beim Umschalten an.
        Serial.println(F("Freigabe abgelaufen"));
        setzeZustand(SCHARF);
      }
      break;
    }

    case ALARM:
      // Ohne Freigabe laeuft der Alarm nach alarmS aus. Steht dann noch
      // jemand im Durchgang, geht es sofort wieder los.
      if (!melodieLaeuft) piepMuster(BUZZER_VOLL, 150, 150);
      if (imZustandSeit() >= alarmS * 1000UL) setzeZustand(SCHARF);
      break;
  }
}

// ---------- Verbindung zum ESP32-CAM ----------
void linkZeileAuswerten(const char *zeile) {
  if (strcmp(zeile, "FREI") == 0) {
    Serial.println(F("Freigabe vom Dashboard"));
    freigeben();
  } else if (strcmp(zeile, "KLINGEL") == 0) {
    Serial.println(F("Es hat geklingelt"));
    if (zustand != ALARM) tonKlingel();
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
    einstellungenSenden();   // Antwort mit den Werten, die jetzt wirklich gelten
  } else if (strncmp(zeile, "PIN:", 4) == 0) {
    if (pinGueltig(zeile + 4)) {
      strcpy(pin, zeile + 4);
      fehlversuche = 0;
      einstellungenSpeichern();
      camLink.print("PIN:OK\r\n");
      Serial.println(F("PIN im Dashboard geaendert"));
    } else {
      camLink.print("PIN:FEHLER\r\n");
    }
  }
}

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
  // kippt, sobald millis() nach ca. 24,8 Tagen ueber 2^31 steigt.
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
    if (strcmp(eingabe, pin) == 0) {
      Serial.println(F("PIN richtig"));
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

// ---------- Innentaster ----------
// Der Taster gibt die Anlage frei - ein verfaelschter Lesewert darf das nicht:
//  - P0 ist unbenutzt und liest immer HIGH. Ist es LOW (z. B. 0x00 bei einer
//    gestoerten Abfrage), wird der Wert verworfen.
//  - Der Taster muss bei zwei Abfragen in Folge gedrueckt sein.
bool innentasterGedrueckt(uint8_t io) {
  return (io & (1 << P_PRUEF)) && !(io & (1 << P_TASTER));
}

void innentasterBedienen(unsigned long jetzt) {
  static unsigned long letzteAbfrage = 0;

  if (jetzt - letzteAbfrage < IO_INTERVALL_MS) return;
  letzteAbfrage = jetzt;

  uint8_t io = ioLesen();
  if (!(io & (1 << P_PRUEF))) return;

  if (!innentasterGedrueckt(io)) {
    tasterGedrueckt = 0;
  } else if (tasterGedrueckt < 2 && ++tasterGedrueckt == 2) {
    Serial.println(F("Innentaster gedrueckt"));
    freigeben();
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
  einstellungenLaden();

  // WLAN wird am Hauptknoten nicht gebraucht - aus spart Strom
  WiFi.persistent(false);
  WiFi.mode(WIFI_OFF);
  WiFi.forceSleepBegin();
  delay(1);

  camLink.begin(9600, SWSERIAL_8N1, PIN_LINK_RX, PIN_LINK_TX, false);

  i2cStarten();
  ioSchreiben(0xFF);   // zweiter Expander: alle Pins als Eingang

  // Innentaster beim Einschalten gedrueckt: PIN und Zeiten auf die Startwerte
  // zuruecksetzen - der Weg, wenn die PIN vergessen ist
  bool zurueckgesetzt = false;
  if (innentasterGedrueckt(ioLesen())) {
    einstellungenStandard();
    einstellungenSpeichern();
    zurueckgesetzt  = true;
    tasterGedrueckt = 2;   // zaehlt erst nach dem Loslassen wieder als Freigabe
    Serial.println(F("Innentaster beim Start gedrueckt - PIN und Zeiten auf Startwerte zurueckgesetzt"));
  }

  keypad.begin();
  keypad.setDebounceTime(30);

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

// ---------- Loop ----------
void loop() {
  unsigned long jetzt = millis();

  sensorenMessen(jetzt);
  keypadBedienen();
  linkBedienen();
  innentasterBedienen(jetzt);

  // Lebenszeichen an die Kamera
  static unsigned long letzteZustandsMeldung = 0;
  if (jetzt - letzteZustandsMeldung >= ZUSTAND_INTERVALL_MS) {
    letzteZustandsMeldung = jetzt;
    zustandSenden();
  }

  zustandBedienen();
  melodieBedienen();
}
