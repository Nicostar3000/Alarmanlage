/*
  Alarmanlage - Hauptknoten
  Board in der IDE: "NodeMCU 1.0 (ESP-12E Module)"

  ESP8266 mit
    - 4x HC-SR04 direkt am Chip (Echo jeweils ueber Spannungsteiler)
    - PCF8574 #1 (0x20): 4x4-Tastenfeld
    - PCF8574 #2 (0x21): P1 Innentaster (P0 nicht mehr benutzt)
    - Aktiver Buzzer direkt an NodeMCU: 3V3, GND, S an RX (GPIO3)
    - Kabelverbindung zum ESP32-CAM ueber D3/D4

  Die komplette Alarmlogik liegt hier. Der ESP32-CAM ist nur Komfort -
  faellt er aus, ueberwacht und alarmiert die Anlage unveraendert weiter.

  Zustaende:
    SCHARF - Sensoren ueberwachen, Ausloesen = Alarm
    FREI   - Durchgang freigegeben, haelt IMMER exakt 20 s (FREIGABE_MS),
             loest in dieser Zeit NIE aus, egal was die Sensoren sehen.
             Die ersten 10 s (BUZZER_FREI_MS) leiser Dauerton, danach still.
    ALARM  - schnelles Piepen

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
const unsigned long FREIGABE_MS        = 20000;  // FREI haelt MINDESTENS so lange, egal ob sich was bewegt
const unsigned long FREIGABE_MAX_MS    = 40000;  // spaetestens danach wird scharf geschaltet, auch wenn noch belegt
const unsigned long BUZZER_FREI_MS     = 10000;  // davon: durchgehender (leiser) Ton fuer die ersten 10 s
const unsigned long ALARM_MS           = 15000;  // Alarm laeuft nach 15 s aus
const unsigned long EINGABE_TIMEOUT_MS = 5000;   // angefangene PIN verfaellt
const uint8_t       MAX_FEHLVERSUCHE   = 5;
const unsigned long SPERRE_MS          = 60000;  // Sperre nach zu vielen Fehlversuchen
// ------------------------------

const unsigned long MESS_INTERVALL_MS    = 50;    // pro Sensor, nacheinander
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

// PWM-Tastgrad fuer den leisen Dauerton waehrend FREI (0-1023, ESP8266-Standardbereich).
// Kleiner = leiser. Je nach Buzzer-Modul kann das auch nur "klicken" statt leiser
// klingen - dann lieber BUZZER_LEISE_PWM erhoehen oder ganz auf tonAn() umstellen.
const int BUZZER_LEISE_PWM = 200;

// Pins am zweiten Portexpander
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

int  grundlinie[4];
bool belegt[4] = { false, false, false, false };

uint8_t       aktuellerSensor   = 0;
unsigned long letzteMessung     = 0;
unsigned long zustandSeit       = 0;

char          eingabe[9];
uint8_t       eingabeLaenge = 0;
unsigned long letzteTaste   = 0;
uint8_t       fehlversuche  = 0;
unsigned long gesperrtBis   = 0;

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

  if (keypadDa && !ioDa) {
    Serial.println(F("  -> Wahrscheinlich haben beide Expander dieselbe Adresse."));
    Serial.println(F("     Beim zweiten die A0-Kappe von der '-'-Seite auf die '+'-Seite umsetzen."));
  } else if (!keypadDa && !ioDa) {
    Serial.println(F("  -> Kein Expander antwortet: VCC (3V3), GND, SDA (D1) und SCL (D2) pruefen."));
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
int messen(uint8_t i) {
  digitalWrite(PIN_TRIG, LOW);
  delayMicroseconds(3);
  digitalWrite(PIN_TRIG, HIGH);
  delayMicroseconds(10);
  digitalWrite(PIN_TRIG, LOW);

  unsigned long dauer = pulseIn(PIN_ECHO[i], HIGH, 25000UL);
  if (dauer == 0) return -1;          // kein Echo
  return (int)(dauer / 58);           // Mikrosekunden -> cm
}

void grundlinieMessen() {
  Serial.println(F("Grundlinie wird gemessen - Durchgang bitte frei halten."));
  for (uint8_t i = 0; i < 4; i++) {
    long summe = 0;
    int  gueltig = 0;
    for (uint8_t n = 0; n < 10; n++) {
      int d = messen(i);
      if (d > 2 && d < 400) { summe += d; gueltig++; }
      delay(60);
    }
    grundlinie[i] = gueltig ? (int)(summe / gueltig) : 200;
    if (gueltig) {
      Serial.printf("Sensor %d: Grundlinie %d cm\n", i + 1, grundlinie[i]);
    } else {
      Serial.printf("Sensor %d: KEIN ECHO - Verkabelung pruefen (5 V, GND, Trig D8, Echo ueber Teiler)\n", i + 1);
    }
  }
}

bool durchgangBelegt() {
  for (uint8_t i = 0; i < 4; i++) if (belegt[i]) return true;
  return false;
}

// ---------- Verbindung zum ESP32-CAM ----------
void zustandSenden() {
  camLink.print("Z:");
  camLink.println((int)zustand);
}

void setzeZustand(Zustand neu) {
  if (zustand == neu) return;
  zustand           = neu;
  zustandSeit       = millis();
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

void linkZeileAuswerten(const String &zeile) {
  if (zeile == "FREI") {
    Serial.println(F("Freigabe vom Dashboard"));
    setzeZustand(FREI);
    tonOk();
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

  if ((long)(gesperrtBis - jetzt) > 0) {
    Serial.println(F("Tastenfeld gesperrt"));
    tonFehler();
    return;
  }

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
      setzeZustand(FREI);
      tonOk();
    } else {
      fehlversuche++;
      Serial.printf("PIN falsch (%d von %d)\n", fehlversuche, MAX_FEHLVERSUCHE);
      eingabeLoeschen();
      tonFehler();
      if (fehlversuche >= MAX_FEHLVERSUCHE) {
        gesperrtBis  = jetzt + SPERRE_MS;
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
  Serial.begin(115200);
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

  pinMode(PIN_BUZZER, OUTPUT);
  digitalWrite(PIN_BUZZER, LOW);   // Buzzer aus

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

  // Sensoren nacheinander abfragen, damit sie sich nicht stoeren
  if (jetzt - letzteMessung >= MESS_INTERVALL_MS) {
    letzteMessung = jetzt;
    int d = messen(aktuellerSensor);
    belegt[aktuellerSensor] =
        (d > 2 && d < grundlinie[aktuellerSensor] - SCHWELLE_CM);
    aktuellerSensor = (aktuellerSensor + 1) % 4;
  }

  keypadBedienen();
  linkBedienen();

  // Innentaster am zweiten Expander, alle 20 ms abfragen
  static unsigned long letzteIoAbfrage = 0;
  static bool          tasterVorher    = false;
  static unsigned long tasterSperre    = 0;
  if (jetzt - letzteIoAbfrage >= 20) {
    letzteIoAbfrage = jetzt;
    bool tasterJetzt = !(ioLesen() & (1 << P_TASTER));
    if (tasterJetzt && !tasterVorher && jetzt - tasterSperre > 300) {
      tasterSperre = jetzt;
      Serial.println(F("Innentaster gedrueckt"));
      setzeZustand(FREI);
      tonOk();
    }
    tasterVorher = tasterJetzt;
  }

  // Lebenszeichen an die Kamera
  static unsigned long letzteZustandsMeldung = 0;
  if (jetzt - letzteZustandsMeldung >= ZUSTAND_INTERVALL_MS) {
    letzteZustandsMeldung = jetzt;
    zustandSenden();
  }

  bool belegtJetzt = durchgangBelegt();

  switch (zustand) {

    case SCHARF:
      if (!melodieLaeuft) tonAus();
      if (belegtJetzt) setzeZustand(ALARM);
      break;

    case FREI: {
      // FREI haelt MINDESTENS FREIGABE_MS, egal was die Sensoren sehen -
      // die Anlage darf waehrend der Freigabe unter keinen Umstaenden ausloesen.
      if (!melodieLaeuft) {
        if (jetzt - zustandSeit < BUZZER_FREI_MS) {
          tonAnLeise();                  // erste 10 s: leiser Dauerton
        } else {
          tonAus();                      // Rest der Freigabe: still
        }
      }
      unsigned long seit = jetzt - zustandSeit;
      if (seit >= FREIGABE_MS) {
        // Nach der Mindestzeit erst scharf schalten, wenn der Bereich frei ist -
        // sonst schlaegt der Sensor sofort beim Umschalten an. Spaetestens nach
        // FREIGABE_MAX_MS aber auf jeden Fall scharf schalten (Sicherheitsnetz).
        if (!belegtJetzt || seit >= FREIGABE_MAX_MS) {
          Serial.println(F("Freigabe abgelaufen"));
          setzeZustand(SCHARF);
        }
      }
      break;
    }

    case ALARM:
      if (!melodieLaeuft) piepMuster(150, 150);
      if (jetzt - zustandSeit >= ALARM_MS) setzeZustand(SCHARF);
      break;
  }

  melodieBedienen();
}
