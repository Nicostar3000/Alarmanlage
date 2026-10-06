/*
  Alarmanlage - Keypad-Knoten
  ESP8266 (NodeMCU) mit 4x4 Matrix-Tastenfeld und Buzzer.

  Bedienung:
    Ziffern eingeben, dann #  -> pruefen
    *                        -> Eingabe loeschen
    5 s ohne Taste           -> Eingabe wird verworfen

  Bei richtiger PIN geht eine Freigabe per ESP-NOW an den Sensorknoten.

  Benoetigte Bibliothek: "Keypad" von Mark Stanley / Alexander Brevig
  (Arduino IDE -> Werkzeuge -> Bibliotheken verwalten -> "Keypad" suchen)
*/

#include <ESP8266WiFi.h>
#include <espnow.h>
#include <Keypad.h>

// ---------- Anpassen ----------
#define AKTIVER_BUZZER true
const char PIN_CODE[] = "1234";        // hier deine PIN eintragen
const uint8_t WIFI_KANAL = 1;          // muss beim Sensorknoten gleich sein
const unsigned long EINGABE_TIMEOUT_MS = 5000;
// ------------------------------

const byte ZEILEN = 4;
const byte SPALTEN = 4;

char tasten[ZEILEN][SPALTEN] = {
  { '1', '2', '3', 'A' },
  { '4', '5', '6', 'B' },
  { '7', '8', '9', 'C' },
  { '*', '0', '#', 'D' }
};

// Zeilen = Ausgaenge, Spalten = Eingaenge mit Pullup
byte zeilenPins[ZEILEN]  = { 16, 5, 4, 14 };   // D0, D1, D2, D5
byte spaltenPins[SPALTEN] = { 12, 13, 0, 2 };  // D6, D7, D3, D4

Keypad keypad = Keypad(makeKeymap(tasten), zeilenPins, spaltenPins, ZEILEN, SPALTEN);

const uint8_t PIN_BUZZER = 15;   // D8
uint8_t broadcastMac[6] = { 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF };

struct Nachricht {
  uint8_t befehl;   // 1 = freigeben, 2 = Zustandsmeldung
  uint8_t wert;
};

char eingabe[9];
uint8_t eingabeLaenge = 0;
unsigned long letzteTaste = 0;

// ---------- Buzzer ----------
void piep(unsigned int dauerMs, unsigned int frequenz = 2000) {
#if AKTIVER_BUZZER
  (void)frequenz;
  digitalWrite(PIN_BUZZER, HIGH);
  delay(dauerMs);
  digitalWrite(PIN_BUZZER, LOW);
#else
  tone(PIN_BUZZER, frequenz);
  delay(dauerMs);
  noTone(PIN_BUZZER);
#endif
}

void tonTastendruck() { piep(40); }

void tonOk() {
  piep(80, 2000); delay(60);
  piep(80, 2600); delay(60);
  piep(160, 3200);
}

void tonFehler() {
  piep(300, 800); delay(120);
  piep(300, 800);
}

// ---------- Hilfsfunktionen ----------
void eingabeLoeschen() {
  eingabeLaenge = 0;
  eingabe[0] = '\0';
}

void freigabeSenden() {
  Nachricht n;
  n.befehl = 1;
  n.wert   = 0;
  esp_now_send(broadcastMac, (uint8_t *)&n, sizeof(n));
}

void beiEmpfang(uint8_t *mac, uint8_t *daten, uint8_t laenge) {
  if (laenge != sizeof(Nachricht)) return;
  Nachricht n;
  memcpy(&n, daten, sizeof(n));
  if (n.befehl == 2) {
    const char *namen[] = { "SCHARF", "FREI", "ALARM" };
    if (n.wert < 3) {
      Serial.print(F("Anlage ist jetzt: "));
      Serial.println(namen[n.wert]);
    }
  }
}

// ---------- Setup ----------
void setup() {
  Serial.begin(115200);
  delay(200);
  Serial.println(F("\nKeypad-Knoten startet"));

  pinMode(PIN_BUZZER, OUTPUT);
  digitalWrite(PIN_BUZZER, LOW);

  keypad.setDebounceTime(30);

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

  eingabeLoeschen();
  Serial.println(F("Bereit - PIN eingeben, mit # bestaetigen"));
}

// ---------- Loop ----------
void loop() {
  char taste = keypad.getKey();

  // Eingabe verfaellt nach einer Weile
  if (eingabeLaenge > 0 && millis() - letzteTaste > EINGABE_TIMEOUT_MS) {
    eingabeLoeschen();
    Serial.println(F("Eingabe verworfen (Timeout)"));
  }

  if (!taste) return;

  letzteTaste = millis();
  tonTastendruck();

  if (taste == '*') {
    eingabeLoeschen();
    Serial.println(F("Eingabe geloescht"));
    return;
  }

  if (taste == '#') {
    if (strcmp(eingabe, PIN_CODE) == 0) {
      Serial.println(F("PIN richtig - Freigabe"));
      freigabeSenden();
      tonOk();
    } else {
      Serial.println(F("PIN falsch"));
      tonFehler();
    }
    eingabeLoeschen();
    return;
  }

  if (eingabeLaenge < sizeof(eingabe) - 1) {
    eingabe[eingabeLaenge++] = taste;
    eingabe[eingabeLaenge] = '\0';
  } else {
    eingabeLoeschen();
    tonFehler();
  }
}
