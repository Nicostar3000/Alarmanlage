/*
  Alarmanlage - Sensorknoten
  ESP8266 (NodeMCU) mit 4x HC-SR04, Buzzer und Innentaster.

  Zustaende:
    SCHARF - Sensoren ueberwachen den Durchgang, Ausloesen = Alarm
    FREI   - Durchgang freigegeben, langsames Piepen
    ALARM  - schnelles Piepen

  Freigabe kommt entweder per ESP-NOW vom Keypad-Knoten
  oder durch den Innentaster.
*/

#include <ESP8266WiFi.h>
#include <espnow.h>

// ---------- Anpassen ----------
#define AKTIVER_BUZZER true    // true = KY-012 (piept selbst), false = passiver Buzzer
const int   SCHWELLE_CM       = 15;      // so viel naeher als die Grundlinie = belegt
const unsigned long FREIGABE_MS      = 20000;  // Freigabe laeuft nach 20 s ab
const unsigned long DURCHGANG_ENDE_MS = 2000;  // 2 s frei = Durchgang beendet
const unsigned long ALARM_MS         = 15000;  // Alarm laeuft nach 15 s aus
const unsigned long MESS_INTERVALL_MS = 50;    // pro Sensor, nacheinander
const uint8_t WIFI_KANAL = 1;
// ------------------------------

const uint8_t PIN_TRIG   = 14;   // D5, gemeinsam fuer alle vier Sensoren
const uint8_t PIN_ECHO[4] = { 5, 4, 12, 13 };  // D1, D2, D6, D7
const uint8_t PIN_BUZZER = 15;   // D8
const uint8_t PIN_TASTER = 0;    // D3, gegen GND

uint8_t broadcastMac[6] = { 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF };

enum Zustand { SCHARF, FREI, ALARM };
Zustand zustand = SCHARF;

struct Nachricht {
  uint8_t befehl;   // 1 = freigeben, 2 = Zustandsmeldung
  uint8_t wert;     // bei befehl 2: der Zustand
};

int  grundlinie[4];
bool belegt[4] = { false, false, false, false };

uint8_t       aktuellerSensor = 0;
unsigned long letzteMessung   = 0;
unsigned long zustandSeit     = 0;
unsigned long freiSeit        = 0;
bool          durchgangBegonnen = false;

bool          buzzerAn      = false;
unsigned long buzzerWechsel = 0;

// ---------- Buzzer ----------
void tonAn() {
  if (buzzerAn) return;
#if AKTIVER_BUZZER
  digitalWrite(PIN_BUZZER, HIGH);
#else
  tone(PIN_BUZZER, 2000);
#endif
  buzzerAn = true;
}

void tonAus() {
  if (!buzzerAn) return;
#if AKTIVER_BUZZER
  digitalWrite(PIN_BUZZER, LOW);
#else
  noTone(PIN_BUZZER);
#endif
  buzzerAn = false;
}

// Piepmuster ohne delay(): an-Zeit und aus-Zeit in ms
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

// ---------- Messung ----------
int messen(uint8_t i) {
  digitalWrite(PIN_TRIG, LOW);
  delayMicroseconds(3);
  digitalWrite(PIN_TRIG, HIGH);
  delayMicroseconds(10);
  digitalWrite(PIN_TRIG, LOW);

  unsigned long dauer = pulseIn(PIN_ECHO[i], HIGH, 25000UL);
  if (dauer == 0) return -1;          // nichts empfangen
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
    Serial.printf("Sensor %d: Grundlinie %d cm\n", i + 1, grundlinie[i]);
  }
}

bool durchgangBelegt() {
  for (uint8_t i = 0; i < 4; i++) if (belegt[i]) return true;
  return false;
}

// ---------- ESP-NOW ----------
void zustandSenden() {
  Nachricht n;
  n.befehl = 2;
  n.wert   = (uint8_t)zustand;
  esp_now_send(broadcastMac, (uint8_t *)&n, sizeof(n));
}

void setzeZustand(Zustand neu) {
  if (zustand == neu) return;
  zustand     = neu;
  zustandSeit = millis();
  tonAus();
  buzzerWechsel = millis();
  durchgangBegonnen = false;
  zustandSenden();

  switch (zustand) {
    case SCHARF: Serial.println(F(">> SCHARF")); break;
    case FREI:   Serial.println(F(">> FREI")); break;
    case ALARM:  Serial.println(F(">> ALARM")); break;
  }
}

void beiEmpfang(uint8_t *mac, uint8_t *daten, uint8_t laenge) {
  if (laenge != sizeof(Nachricht)) return;
  Nachricht n;
  memcpy(&n, daten, sizeof(n));
  if (n.befehl == 1) {
    Serial.println(F("Freigabe empfangen"));
    setzeZustand(FREI);
  }
}

// ---------- Setup ----------
void setup() {
  Serial.begin(115200);
  delay(200);
  Serial.println(F("\nSensorknoten startet"));

  pinMode(PIN_TRIG, OUTPUT);
  digitalWrite(PIN_TRIG, LOW);
  for (uint8_t i = 0; i < 4; i++) pinMode(PIN_ECHO[i], INPUT);
  pinMode(PIN_BUZZER, OUTPUT);
  digitalWrite(PIN_BUZZER, LOW);
  pinMode(PIN_TASTER, INPUT_PULLUP);

  WiFi.mode(WIFI_STA);
  WiFi.disconnect();
  wifi_set_channel(WIFI_KANAL);

  if (esp_now_init() != 0) {
    Serial.println(F("ESP-NOW Fehler"));
    return;
  }
  esp_now_set_self_role(ESP_NOW_ROLE_COMBO);
  esp_now_add_peer(broadcastMac, ESP_NOW_ROLE_COMBO, WIFI_KANAL, NULL, 0);
  esp_now_register_recv_cb(beiEmpfang);

  Serial.print(F("Eigene MAC: "));
  Serial.println(WiFi.macAddress());

  grundlinieMessen();
  zustandSeit = millis();
  Serial.println(F(">> SCHARF"));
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

  // Innentaster
  static unsigned long tasterEntprellt = 0;
  if (digitalRead(PIN_TASTER) == LOW && jetzt - tasterEntprellt > 500) {
    tasterEntprellt = jetzt;
    Serial.println(F("Innentaster gedrueckt"));
    setzeZustand(FREI);
  }

  bool belegtJetzt = durchgangBelegt();

  // Zeit im Zustand immer mit frischem millis() messen, nie mit "jetzt": Kam
  // die Freigabe erst nach "jetzt" (Innentaster, ESP-NOW), laege zustandSeit
  // NACH "jetzt", die Differenz liefe unter null und FREI waere sofort
  // "abgelaufen".
  switch (zustand) {

    case SCHARF:
      tonAus();
      if (belegtJetzt) setzeZustand(ALARM);
      break;

    case FREI:
      piepMuster(120, 900);                 // langsames Piepen
      if (belegtJetzt) {
        durchgangBegonnen = true;
        freiSeit = jetzt;
      } else if (durchgangBegonnen && jetzt - freiSeit >= DURCHGANG_ENDE_MS) {
        Serial.println(F("Durchgang beendet"));
        setzeZustand(SCHARF);
      }
      if (zustand == FREI && millis() - zustandSeit >= FREIGABE_MS) {
        Serial.println(F("Freigabe abgelaufen"));
        setzeZustand(SCHARF);
      }
      break;

    case ALARM:
      piepMuster(150, 150);                 // schnelles Piepen
      if (millis() - zustandSeit >= ALARM_MS) setzeZustand(SCHARF);
      break;
  }
}
