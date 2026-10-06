/*
  Alarmanlage - Kameraknoten
  ESP32-CAM (AI-Thinker) mit Webdashboard, Live-Bild, Klingelknopf und
  Push-Meldungen.

  Aufgaben:
    - Live-Bild im Browser; Aufloesung und Kompression im Dashboard einstellbar
    - Klingelknopf: Ding-Dong am Hauptknoten, Meldung im Dashboard, Push
    - Freischalten bzw. Alarm ausschalten aus der Ferne ueber das Dashboard
    - Ereignisliste (Klingel, Alarm, Freigabe, Verbindung)
    - Push-Meldungen mit Foto ueber ntfy und/oder Telegram

  Der ESP32-CAM ist NICHT fuer den Alarm zustaendig. Die Alarmlogik liegt
  komplett im ESP8266, damit die Anlage auch ohne Router und Internet
  weiterlaeuft. Dieses Board ist reiner Komfort.

  Verbindung zum ESP8266 (zwei Draehte plus GND):
    ESP32-CAM GPIO14 (TX) --> ESP8266 D3 (GPIO0, RX)
    ESP32-CAM GPIO13 (RX) <-- ESP8266 D4 (GPIO2, TX)
    GND beider Boards verbinden - an der Kamera NUR den GND neben 5V

  Protokoll (Textzeilen, 9600 Baud):
    CAM -> ESP8266 : FREI        Freigabe aus dem Dashboard
                     KLINGEL     Klingelknopf wurde gedrueckt
                     IP:x.x.x.x  Adresse des Dashboards, alle 10 s
    ESP8266 -> CAM : Z:0/1/2     Zustand SCHARF/FREI/ALARM

  Board in der IDE: "AI Thinker ESP32-CAM"
  Partition Scheme: "Huge APP (3MB No OTA/1MB SPIFFS)"
  Keine zusaetzlichen Bibliotheken noetig - alles steckt im ESP32-Boardpaket.
  Zum Sketch gehoert die Datei stream.cpp im selben Ordner (Live-Bild).

  Nicht zu verwechseln mit dem Espressif-Beispiel "CameraWebServer": Das
  zeigt nur das Kamerabild und spricht nicht mit dem Hauptknoten.
*/

#include "esp_camera.h"
#include <WiFi.h>
#include <WiFiClientSecure.h>
#include <HTTPClient.h>
#include <WebServer.h>
#include <ESPmDNS.h>
#include <Preferences.h>
#include <time.h>

// ---------- Anpassen ----------
const char* WLAN_SSID     = "DEIN_WLAN";
const char* WLAN_PASSWORT = "DEIN_WLAN_PASSWORT";
const char* DASHBOARD_PW  = "geheim";       // Passwort fuers Freischalten - lang waehlen, nicht "geheim" lassen
const char* MDNS_NAME     = "alarmanlage";  // Dashboard auch unter http://alarmanlage.local
const unsigned long KLINGEL_ANZEIGE_MS  = 60000;  // Klingeln 60 s im Dashboard zeigen
const uint8_t       PW_MAX_FEHLVERSUCHE = 5;      // falsche Passwoerter bis zur Sperre
const unsigned long PW_SPERRE_MS        = 60000;  // Sperre fuers Freischalten nach zu vielen Fehlversuchen

// Feste Adresse fuers Dashboard. Muss im Netz deines WLANs liegen und darf
// von keinem anderen Geraet benutzt werden. Router, Netzmaske und DNS holt
// sich der Sketch selbst. Passt die Adresse nicht zum WLAN oder ist sie
// belegt, bleibt es bei der automatisch vergebenen - die steht im Monitor.
const bool      FESTE_IP_NUTZEN = true;
const IPAddress FESTE_IP(192, 168, 178, 250);

// Push-Meldungen bei Klingel (mit Foto), Alarm (mit Foto) und wenn der
// Hauptknoten nicht mehr erreichbar ist. Leer lassen = aus. Beide Dienste
// gleichzeitig gehen auch. Einrichtung siehe Projektdokumentation.
const char* NTFY_THEMA     = "";                 // z. B. "alarmanlage-k7x2q9wm" - wer den Namen kennt, liest mit
const char* NTFY_SERVER    = "https://ntfy.sh";
const char* TELEGRAM_TOKEN = "";                 // vom @BotFather, z. B. "123456789:AAH..."
const char* TELEGRAM_CHAT  = "";                 // eigene Chat-ID, z. B. "123456789"
const unsigned long PUSH_KLINGEL_PAUSE_MS = 15000;  // hoechstens eine Klingel-Meldung pro 15 s

// Zeitzone fuer die Uhrzeit in Ereignisliste und Push (Deutschland, mit Sommerzeit)
const char* ZEITZONE = "CET-1CEST,M3.5.0,M10.5.0/3";
// ------------------------------

const unsigned long IP_MELDEN_MS    = 10000;  // IP regelmaessig melden, falls der ESP8266 spaeter startet
const unsigned long LINK_TIMEOUT_MS = 6000;   // so lange keine Zustandsmeldung (kommt alle 2 s) = Hauptknoten weg

// Pins
const int PIN_KLINGEL = 15;   // Taster gegen GND
const int PIN_LINK_TX = 14;   // zum ESP8266
const int PIN_LINK_RX = 13;   // vom ESP8266

// Kamerapins AI-Thinker ESP32-CAM
#define PWDN_GPIO_NUM     32
#define RESET_GPIO_NUM    -1
#define XCLK_GPIO_NUM      0
#define SIOD_GPIO_NUM     26
#define SIOC_GPIO_NUM     27
#define Y9_GPIO_NUM       35
#define Y8_GPIO_NUM       34
#define Y7_GPIO_NUM       39
#define Y6_GPIO_NUM       36
#define Y5_GPIO_NUM       21
#define Y4_GPIO_NUM       19
#define Y3_GPIO_NUM       18
#define Y2_GPIO_NUM        5
#define VSYNC_GPIO_NUM    25
#define HREF_GPIO_NUM     23
#define PCLK_GPIO_NUM     22

void streamStarten();   // in stream.cpp

// ---------- Globale Daten ----------
// Alle eigenen Typen stehen vor der ersten Funktion: Die Arduino-IDE setzt
// die Funktionsprototypen dorthin, und dort muessen die Typen bekannt sein.

WebServer      server(80);
HardwareSerial hauptLink(1);   // nicht "link" nennen - so heisst schon eine Systemfunktion
Preferences    einstellungen;

// Zustand der Anlage, wie ihn der Hauptknoten meldet
uint8_t       anlagenZustand        = 0;      // 0 SCHARF, 1 FREI, 2 ALARM
bool          zustandBekannt        = false;  // schon eine gueltige Meldung bekommen
unsigned long letzteZustandsMeldung = 0;
char          linkPuffer[33];
uint8_t       linkLaenge            = 0;

// Klingel
bool          klingelAktiv = false;
unsigned long klingelZeit  = 0;

// Sperre fuers Dashboard-Passwort
uint8_t       pwFehlversuche = 0;
bool          pwGesperrt     = false;
unsigned long pwGesperrtSeit = 0;

// Kamera-Einstellungen, werden im Flash gespeichert
struct Aufloesung { framesize_t groesse; const char *name; };
const Aufloesung AUFLOESUNGEN[] = {
  { FRAMESIZE_QQVGA, "160 x 120" },
  { FRAMESIZE_QVGA,  "320 x 240" },
  { FRAMESIZE_CIF,   "400 x 296" },
  { FRAMESIZE_VGA,   "640 x 480" },
  { FRAMESIZE_SVGA,  "800 x 600" },
  { FRAMESIZE_XGA,   "1024 x 768" },
  { FRAMESIZE_HD,    "1280 x 720" },
  { FRAMESIZE_SXGA,  "1280 x 1024" },
  { FRAMESIZE_UXGA,  "1600 x 1200" },
};
const uint8_t AUFLOESUNG_ANZAHL   = sizeof(AUFLOESUNGEN) / sizeof(AUFLOESUNGEN[0]);
const uint8_t AUFLOESUNG_STANDARD = 3;   // 640 x 480
const uint8_t QUALITAET_STANDARD  = 12;  // JPEG: 10 = beste Qualitaet, 40 = kleinste Datei

uint8_t aufloesungMax = AUFLOESUNG_ANZAHL - 1;   // ohne PSRAM weniger, siehe kameraStarten()
uint8_t aufloesung    = AUFLOESUNG_STANDARD;
uint8_t qualitaet     = QUALITAET_STANDARD;
bool    gedreht       = false;

// Ereignisliste fuers Dashboard (Ringpuffer, die letzten 10)
struct Ereignis { unsigned long ms; time_t zeit; char text[48]; };
const uint8_t EREIGNIS_MAX = 10;
Ereignis ereignisse[EREIGNIS_MAX];
uint8_t  ereignisAnzahl  = 0;
uint8_t  ereignisSchreib = 0;   // hier kommt das naechste hin

// Push-Meldungen laufen in einem eigenen Task: Eine verschluesselte
// Verbindung aufzubauen und ein Foto hochzuladen dauert ein paar Sekunden,
// und so lange sollen Klingel, Dashboard und Verbindung nicht stehen.
enum PushArt { PUSH_KLINGEL, PUSH_ALARM, PUSH_VERBINDUNG };
QueueHandle_t pushWarteschlange = NULL;

// ---------- Hilfsfunktionen ----------
bool zeitBekannt() {
  return time(nullptr) > 1700000000;   // NTP hat geantwortet
}

void uhrzeitText(time_t t, char *ziel, size_t laenge) {
  struct tm zeit;
  localtime_r(&t, &zeit);
  strftime(ziel, laenge, "%H:%M", &zeit);
}

String urlKodiert(const char *text) {
  String ergebnis;
  for (const char *p = text; *p; p++) {
    uint8_t c = (uint8_t)*p;
    if (isalnum(c) || c == '-' || c == '_' || c == '.' || c == '~') {
      ergebnis += (char)c;
    } else {
      char hex[4];
      snprintf(hex, sizeof(hex), "%%%02X", c);
      ergebnis += hex;
    }
  }
  return ergebnis;
}

void ereignisMerken(const char *text) {
  Ereignis &e = ereignisse[ereignisSchreib];
  e.ms   = millis();
  e.zeit = zeitBekannt() ? time(nullptr) : 0;
  strncpy(e.text, text, sizeof(e.text) - 1);
  e.text[sizeof(e.text) - 1] = '\0';
  ereignisSchreib = (ereignisSchreib + 1) % EREIGNIS_MAX;
  if (ereignisAnzahl < EREIGNIS_MAX) ereignisAnzahl++;
  Serial.printf("Ereignis: %s\n", text);
}

// ---------- Kamera ----------
void kameraEinstellen() {
  if (aufloesung > aufloesungMax) aufloesung = aufloesungMax;
  if (qualitaet < 10) qualitaet = 10;
  if (qualitaet > 40) qualitaet = 40;

  sensor_t *s = esp_camera_sensor_get();
  if (!s) return;
  s->set_framesize(s, AUFLOESUNGEN[aufloesung].groesse);
  s->set_quality(s, qualitaet);
  s->set_vflip(s, gedreht ? 1 : 0);     // 180 Grad = senkrecht und waagerecht spiegeln
  s->set_hmirror(s, gedreht ? 1 : 0);
}

void einstellungenLaden() {
  einstellungen.begin("kamera", false);
  aufloesung = einstellungen.getUChar("aufloesung", AUFLOESUNG_STANDARD);
  qualitaet  = einstellungen.getUChar("qualitaet", QUALITAET_STANDARD);
  gedreht    = einstellungen.getBool("gedreht", false);
  einstellungen.end();
}

void einstellungenSpeichern() {
  einstellungen.begin("kamera", false);
  einstellungen.putUChar("aufloesung", aufloesung);
  einstellungen.putUChar("qualitaet", qualitaet);
  einstellungen.putBool("gedreht", gedreht);
  einstellungen.end();
}

bool kameraStarten() {
  camera_config_t config = {};   // alles auf 0 - sonst stehen in nicht gesetzten Feldern Zufallswerte
  config.ledc_channel = LEDC_CHANNEL_0;
  config.ledc_timer   = LEDC_TIMER_0;
  config.pin_d0 = Y2_GPIO_NUM;
  config.pin_d1 = Y3_GPIO_NUM;
  config.pin_d2 = Y4_GPIO_NUM;
  config.pin_d3 = Y5_GPIO_NUM;
  config.pin_d4 = Y6_GPIO_NUM;
  config.pin_d5 = Y7_GPIO_NUM;
  config.pin_d6 = Y8_GPIO_NUM;
  config.pin_d7 = Y9_GPIO_NUM;
  config.pin_xclk = XCLK_GPIO_NUM;
  config.pin_pclk = PCLK_GPIO_NUM;
  config.pin_vsync = VSYNC_GPIO_NUM;
  config.pin_href = HREF_GPIO_NUM;
  config.pin_sccb_sda = SIOD_GPIO_NUM;
  config.pin_sccb_scl = SIOC_GPIO_NUM;
  config.pin_pwdn = PWDN_GPIO_NUM;
  config.pin_reset = RESET_GPIO_NUM;
  config.xclk_freq_hz = 20000000;
  config.pixel_format = PIXFORMAT_JPEG;

  // Mit der groessten Aufloesung starten: Die Bildpuffer werden dabei fuer
  // diese Groesse angelegt. Danach laesst sich jederzeit kleiner und wieder
  // groesser stellen (kameraEinstellen()).
  if (psramFound()) {
    config.frame_size   = FRAMESIZE_UXGA;
    config.jpeg_quality = 10;
    config.fb_count     = 2;
    config.fb_location  = CAMERA_FB_IN_PSRAM;
    config.grab_mode    = CAMERA_GRAB_LATEST;      // immer das neueste Bild, kein altes aus dem Puffer
  } else {
    config.frame_size   = FRAMESIZE_SVGA;
    config.jpeg_quality = 12;
    config.fb_count     = 1;
    config.fb_location  = CAMERA_FB_IN_DRAM;
    config.grab_mode    = CAMERA_GRAB_WHEN_EMPTY;
    aufloesungMax       = 4;                       // ohne PSRAM hoechstens 800 x 600
  }

  esp_err_t err = esp_camera_init(&config);
  if (err != ESP_OK) {
    Serial.printf("Kamera-Fehler 0x%x\n", err);
    return false;
  }
  kameraEinstellen();
  return true;
}

// ---------- Push-Meldungen ----------
bool pushAktiv() {
  return NTFY_THEMA[0] || (TELEGRAM_TOKEN[0] && TELEGRAM_CHAT[0]);
}

// Aus loop() aufrufen - kehrt sofort zurueck, gesendet wird im Push-Task
void pushAusloesen(PushArt art) {
  if (!pushWarteschlange) return;
  uint8_t a = art;
  xQueueSend(pushWarteschlange, &a, 0);   // Warteschlange voll: Meldung verwerfen statt warten
}

// ntfy: Mit Foto wird das Bild per PUT hochgeladen und der Text als Parameter
// angehaengt, ohne Foto ist der Text der Inhalt.
bool ntfySenden(const char *titel, const char *text, const char *tags, uint8_t prio,
                const uint8_t *bild, size_t bildLaenge) {
  WiFiClientSecure client;
  client.setInsecure();   // Zertifikat wird nicht geprueft - siehe "Grenzen" in der Doku
  HTTPClient http;

  String url = String(NTFY_SERVER) + "/" + NTFY_THEMA +
               "?title=" + urlKodiert(titel) + "&tags=" + tags + "&priority=" + String(prio);
  if (bild) url += "&filename=bild.jpg&message=" + urlKodiert(text);

  if (!http.begin(client, url)) return false;
  http.setTimeout(15000);
  int code = bild ? http.PUT((uint8_t *)bild, bildLaenge)
                  : http.POST((uint8_t *)text, strlen(text));
  http.end();
  return code >= 200 && code < 300;
}

// Telegram: sendPhoto bzw. sendMessage als multipart/form-data
bool telegramSenden(const char *titel, const char *text, const uint8_t *bild, size_t bildLaenge) {
  WiFiClientSecure client;
  client.setInsecure();   // Zertifikat wird nicht geprueft - siehe "Grenzen" in der Doku
  if (!client.connect("api.telegram.org", 443)) return false;

  const char *grenze = "AlarmanlageGrenze7d3f";
  String kopf = String("--") + grenze + "\r\n" +
                "Content-Disposition: form-data; name=\"chat_id\"\r\n\r\n" + TELEGRAM_CHAT + "\r\n" +
                "--" + grenze + "\r\n" +
                "Content-Disposition: form-data; name=\"" + (bild ? "caption" : "text") + "\"\r\n\r\n" +
                titel + "\n" + text + "\r\n";
  if (bild) {
    kopf += String("--") + grenze + "\r\n" +
            "Content-Disposition: form-data; name=\"photo\"; filename=\"bild.jpg\"\r\n" +
            "Content-Type: image/jpeg\r\n\r\n";
  }
  String ende = String(bild ? "\r\n" : "") + "--" + grenze + "--\r\n";
  size_t laenge = kopf.length() + (bild ? bildLaenge : 0) + ende.length();

  client.print(String("POST /bot") + TELEGRAM_TOKEN + (bild ? "/sendPhoto" : "/sendMessage") + " HTTP/1.1\r\n" +
               "Host: api.telegram.org\r\n" +
               "Content-Type: multipart/form-data; boundary=" + grenze + "\r\n" +
               "Content-Length: " + String((unsigned long)laenge) + "\r\n" +
               "Connection: close\r\n\r\n");
  client.print(kopf);
  if (bild) {
    for (size_t i = 0; i < bildLaenge; i += 1024) {
      size_t n = bildLaenge - i;
      if (n > 1024) n = 1024;
      client.write(bild + i, n);
    }
  }
  client.print(ende);

  // Erste Zeile der Antwort, z. B. "HTTP/1.1 200 OK"
  unsigned long start = millis();
  while (client.connected() && !client.available() && millis() - start < 15000) delay(10);
  String status = client.readStringUntil('\n');
  client.stop();
  return status.indexOf(" 200") > 0;
}

void pushAufgabe(void *parameter) {
  uint8_t art;
  for (;;) {
    if (xQueueReceive(pushWarteschlange, &art, portMAX_DELAY) != pdTRUE) continue;
    if (WiFi.status() != WL_CONNECTED) {
      Serial.println("Push: kein WLAN - Meldung verworfen");
      continue;
    }

    const char *titel;
    const char *text;
    const char *tags;
    uint8_t     prio;
    bool        mitFoto;
    switch (art) {
      case PUSH_KLINGEL:
        titel = "Es hat geklingelt"; text = "Jemand steht vor der Tür.";
        tags = "bell"; prio = 4; mitFoto = true;
        break;
      case PUSH_ALARM:
        titel = "ALARM"; text = "Die Alarmanlage hat ausgelöst.";
        tags = "rotating_light"; prio = 5; mitFoto = true;
        break;
      default:
        titel = "Alarmanlage nicht erreichbar"; text = "Der Kameraknoten bekommt keine Meldungen mehr vom Hauptknoten.";
        tags = "warning"; prio = 4; mitFoto = false;
        break;
    }

    char zeile[128];
    if (zeitBekannt()) {
      char uhr[8];
      uhrzeitText(time(nullptr), uhr, sizeof(uhr));
      snprintf(zeile, sizeof(zeile), "%s (%s Uhr)", text, uhr);
    } else {
      snprintf(zeile, sizeof(zeile), "%s", text);
    }

    // Foto kopieren und den Kamerapuffer gleich zurueckgeben - das Hochladen
    // dauert, und so lange fehlte dem Live-Bild sonst ein Puffer.
    uint8_t *bild = NULL;
    size_t   bildLaenge = 0;
    if (mitFoto) {
      camera_fb_t *fb = esp_camera_fb_get();
      if (fb) {
        bild = (uint8_t *)(psramFound() ? ps_malloc(fb->len) : malloc(fb->len));
        if (bild) {
          memcpy(bild, fb->buf, fb->len);
          bildLaenge = fb->len;
        }
        esp_camera_fb_return(fb);
      }
    }

    if (NTFY_THEMA[0]) {
      bool ok = ntfySenden(titel, zeile, tags, prio, bild, bildLaenge);
      Serial.printf("Push ntfy: %s\n", ok ? "gesendet" : "FEHLER");
    }
    if (TELEGRAM_TOKEN[0] && TELEGRAM_CHAT[0]) {
      bool ok = telegramSenden(titel, zeile, bild, bildLaenge);
      Serial.printf("Push Telegram: %s\n", ok ? "gesendet" : "FEHLER");
    }
    free(bild);
  }
}

// ---------- Verbindung zum ESP8266 ----------
// Der Hauptknoten meldet seinen Zustand alle 2 s. Bleibt das aus, ist er
// aus, abgesteckt oder die Leitung ist unterbrochen - dann darf das
// Dashboard keinen alten Zustand mehr anzeigen.
bool hauptknotenVerbunden() {
  return zustandBekannt && millis() - letzteZustandsMeldung < LINK_TIMEOUT_MS;
}

void zustandUebernehmen(uint8_t neu) {
  if (zustandBekannt && neu != anlagenZustand) {
    if (neu == 2) {
      ereignisMerken("ALARM");
      pushAusloesen(PUSH_ALARM);
    } else if (neu == 1) {
      ereignisMerken("Freigegeben");
    } else if (anlagenZustand == 2) {
      ereignisMerken("Alarm beendet");
    }
  }
  anlagenZustand        = neu;
  zustandBekannt        = true;
  letzteZustandsMeldung = millis();
}

void linkBedienen() {
  while (hauptLink.available()) {
    char c = hauptLink.read();
    if (c == '\n') {
      linkPuffer[linkLaenge] = '\0';
      // Nur "Z:0" bis "Z:2" annehmen. Stoerungen auf der Leitung duerfen
      // weder einen falschen Zustand anzeigen noch als Lebenszeichen gelten.
      if (linkLaenge == 3 && linkPuffer[0] == 'Z' && linkPuffer[1] == ':' &&
          linkPuffer[2] >= '0' && linkPuffer[2] <= '2') {
        zustandUebernehmen(linkPuffer[2] - '0');
      }
      linkLaenge = 0;
    } else if (c != '\r' && linkLaenge < sizeof(linkPuffer) - 1) {
      linkPuffer[linkLaenge++] = c;
    }
  }
}

// Meldet, wenn der Hauptknoten verstummt und wenn er wieder da ist
void verbindungUeberwachen() {
  static bool warVerbunden    = false;
  static bool verlustGemeldet = false;
  bool verbunden = hauptknotenVerbunden();
  if (warVerbunden && !verbunden) {
    ereignisMerken("Keine Verbindung zum Hauptknoten");
    pushAusloesen(PUSH_VERBINDUNG);
    verlustGemeldet = true;
  } else if (!warVerbunden && verbunden && verlustGemeldet) {
    ereignisMerken("Hauptknoten wieder erreichbar");
    verlustGemeldet = false;
  }
  warVerbunden = verbunden;
}

// ---------- Klingel ----------
// Entprellt: zaehlt erst, wenn der Knopf 30 ms stabil gedrueckt ist, und
// klingelt pro Druck nur einmal, auch wenn jemand ihn festhaelt.
void klingelBedienen() {
  static bool          rohVorher     = false;
  static unsigned long rohSeit       = 0;
  static bool          gedrueckt     = false;
  static unsigned long letzteKlingel = 0;
  static unsigned long letzterPush   = 0;
  static bool          schonGepusht  = false;

  bool roh = (digitalRead(PIN_KLINGEL) == LOW);
  if (roh != rohVorher) {
    rohVorher = roh;
    rohSeit   = millis();
  }
  if (roh != gedrueckt && millis() - rohSeit >= 30) {
    gedrueckt = roh;
    if (gedrueckt && millis() - letzteKlingel > 1000) {
      letzteKlingel = millis();
      klingelAktiv  = true;
      klingelZeit   = millis();
      hauptLink.println("KLINGEL");
      ereignisMerken("Es hat geklingelt");
      if (!schonGepusht || millis() - letzterPush >= PUSH_KLINGEL_PAUSE_MS) {
        letzterPush  = millis();
        schonGepusht = true;
        pushAusloesen(PUSH_KLINGEL);
      }
    }
  }

  if (klingelAktiv && millis() - klingelZeit > KLINGEL_ANZEIGE_MS) {
    klingelAktiv = false;
  }
}

// ---------- WLAN ----------
// Wartet bis zu 20 s auf das WLAN.
bool wlanVerbinden() {
  WiFi.begin(WLAN_SSID, WLAN_PASSWORT);
  Serial.print("Verbinde mit WLAN");
  unsigned long start = millis();
  while (WiFi.status() != WL_CONNECTED && millis() - start < 20000) {
    delay(500);
    Serial.print(".");
  }
  Serial.println();
  return WiFi.status() == WL_CONNECTED;
}

// Wechselt von der automatisch vergebenen Adresse auf FESTE_IP. Router,
// Netzmaske und DNS werden aus der automatischen Vergabe uebernommen. Liegt
// FESTE_IP nicht im Netz dieses WLANs, bleibt alles, wie es ist - sonst waere
// das Dashboard gar nicht mehr erreichbar.
void festeIpUebernehmen() {
  IPAddress ip     = WiFi.localIP();
  IPAddress router = WiFi.gatewayIP();
  IPAddress maske  = WiFi.subnetMask();
  IPAddress dns    = WiFi.dnsIP();

  for (uint8_t i = 0; i < 4; i++) {
    if ((ip[i] & maske[i]) != (FESTE_IP[i] & maske[i])) {
      Serial.printf("FESTE_IP %s passt nicht zu diesem WLAN (Adresse %s, Maske %s).\n",
                    FESTE_IP.toString().c_str(), ip.toString().c_str(),
                    maske.toString().c_str());
      Serial.println("Bleibe bei der automatisch vergebenen Adresse.");
      return;
    }
  }

  Serial.printf("Wechsle auf feste IP %s\n", FESTE_IP.toString().c_str());
  WiFi.disconnect();
  delay(200);
  WiFi.config(FESTE_IP, router, maske, dns);
  if (!wlanVerbinden()) {
    // Sonst bliebe das Dashboard dauerhaft unerreichbar
    Serial.println("Mit fester IP keine Verbindung - ist die Adresse schon vergeben?");
    Serial.println("Zurueck zur automatisch vergebenen Adresse.");
    WiFi.disconnect();
    delay(200);
    WiFi.config(IPAddress(), IPAddress(), IPAddress());   // 0.0.0.0 = wieder automatisch
    wlanVerbinden();
  }
}

// Kuemmert sich auch um den Fall, dass das WLAN erst nach setup() steht.
void wlanBedienen() {
  static bool          verbunden       = false;
  static bool          ersteVerbindung = true;
  static bool          mdnsLaeuft      = false;
  static unsigned long letzteIpMeldung = 0;

  bool jetztVerbunden = (WiFi.status() == WL_CONNECTED);

  // Beim ersten Verbinden - egal wann - feste IP und Uhrzeit einrichten
  if (jetztVerbunden && ersteVerbindung) {
    ersteVerbindung = false;
    if (FESTE_IP_NUTZEN) {
      festeIpUebernehmen();
      jetztVerbunden = (WiFi.status() == WL_CONNECTED);
    }
    configTzTime(ZEITZONE, "pool.ntp.org", "time.nist.gov");
  }
  if (jetztVerbunden && !verbunden) {
    Serial.print("Dashboard erreichbar unter: http://");
    Serial.println(WiFi.localIP());
    if (!mdnsLaeuft && MDNS.begin(MDNS_NAME)) {
      MDNS.addService("http", "tcp", 80);
      mdnsLaeuft = true;
    }
    if (mdnsLaeuft) Serial.printf("                      oder: http://%s.local\n", MDNS_NAME);
    letzteIpMeldung = millis() - IP_MELDEN_MS;   // IP sofort melden
  }
  verbunden = jetztVerbunden;

  if (verbunden && millis() - letzteIpMeldung >= IP_MELDEN_MS) {
    letzteIpMeldung = millis();
    hauptLink.print("IP:");
    hauptLink.println(WiFi.localIP());
  }
}

// ---------- Webseite ----------
const char SEITE[] PROGMEM = R"HTML(
<!DOCTYPE html><html lang="de"><head>
<meta charset="utf-8"><meta name="viewport" content="width=device-width,initial-scale=1">
<title>Alarmanlage</title>
<style>
:root{--bg:#1c1c1e;--karte:#2c2c2e;--feld:#3a3a3c;--rand:#48484a;--text:#eee;--leise:#8e8e93;--blau:#0a84ff}
*{box-sizing:border-box}
body{font-family:system-ui,sans-serif;margin:0;padding:16px;background:var(--bg);color:var(--text)}
main{max-width:680px;margin:0 auto}
header{display:flex;justify-content:space-between;align-items:center;gap:8px;margin-bottom:12px}
h1{font-size:20px;font-weight:600;margin:0}
h2{font-size:15px;font-weight:600;margin:0 0 8px}
.bildrahmen{position:relative;background:#000;border-radius:12px;overflow:hidden;aspect-ratio:4/3}
.bildrahmen img{width:100%;height:100%;object-fit:contain;display:block}
.marke{position:absolute;top:8px;left:8px;font-size:12px;padding:2px 8px;border-radius:999px;background:rgba(0,0,0,.6);color:#fff}
.karte{background:var(--karte);border-radius:12px;padding:16px;margin-top:12px}
.status{font-weight:600;padding:4px 12px;border-radius:999px;font-size:14px;white-space:nowrap}
.scharf{background:#2d4a2d;color:#9fe1a0}
.frei{background:#4a4522;color:#f0d97b}
.alarm{background:#4a2626;color:#ff9a9a}
.weg{background:var(--feld);color:#aeaeb2}
.klingel{background:#1e3a5f;color:#8fc4ff;padding:12px;border-radius:8px;margin-bottom:12px;font-weight:600}
form{display:flex;gap:8px}
input,select,button{font:inherit;font-size:16px;padding:10px;border-radius:8px;border:1px solid var(--rand);background:var(--feld);color:var(--text)}
input[type=password]{flex:1;min-width:0}
button{background:var(--blau);border:none;font-weight:600;cursor:pointer;white-space:nowrap}
button.aus{background:#d70015}
.hinweis{color:var(--leise);font-size:13px;margin-top:8px;min-height:1em}
ul{list-style:none;margin:0;padding:0}
li{display:flex;gap:12px;padding:6px 0;border-top:1px solid var(--feld);font-size:14px}
li:first-child{border-top:none}
li time{color:var(--leise);min-width:72px}
summary{cursor:pointer;font-weight:600;font-size:15px}
label{display:block;margin-top:12px;font-size:14px;color:var(--leise)}
label select,label input[type=range]{display:block;width:100%;margin-top:6px}
label.haken{display:flex;align-items:center;gap:8px;color:var(--text)}
</style></head><body><main>
<header><h1>Alarmanlage</h1><span id="status" class="status weg">...</span></header>
<div class="bildrahmen"><img id="bild" alt="Kamerabild"><span id="modus" class="marke">...</span></div>
<div class="karte">
  <div id="klingelbox"></div>
  <form id="freiform">
    <input id="pw" type="password" placeholder="Passwort" autocomplete="current-password">
    <button id="knopf" type="submit">Freischalten</button>
  </form>
  <div class="hinweis" id="meldung"></div>
</div>
<div class="karte"><h2>Ereignisse</h2><ul id="liste"></ul></div>
<div class="karte"><details><summary>Kamera</summary>
  <label>Aufl&ouml;sung<select id="aufl"></select></label>
  <label>Kompression: <span id="qwert"></span><input id="qual" type="range" min="10" max="40"></label>
  <div class="hinweis">Kleinere Aufl&ouml;sung und mehr Kompression = fl&uuml;ssigeres Bild.</div>
  <label class="haken"><input id="dreh" type="checkbox"> Bild um 180&deg; drehen</label>
</details></div>
</main>
<script>
const $=id=>document.getElementById(id);

// Live-Bild vom Stream auf Port 81. Kommt nach 5 s kein Bild - etwa weil
// schon ein anderer Browser streamt -, holt die Seite laufend Einzelbilder,
// das naechste immer erst, wenn das vorige da ist.
const bild=$('bild'),modus=$('modus');
let standbild=false;
function einzelbild(){bild.src='/capture?t='+Date.now();}
function aufEinzelbilder(){
  if(standbild)return;
  standbild=true;modus.textContent='Einzelbilder';
  bild.onload=()=>setTimeout(einzelbild,300);
  bild.onerror=()=>setTimeout(einzelbild,2000);
  einzelbild();
}
bild.onerror=aufEinzelbilder;
bild.src='http://'+location.hostname+':81/stream';
modus.textContent='Live';
setTimeout(()=>{if(!bild.naturalWidth)aufEinzelbilder();},5000);

// Zustand, Klingel und Ereignisse
const namen=['Scharf','Freigegeben','ALARM'],klassen=['scharf','frei','alarm'];
function zeige(text,klasse){const s=$('status');s.textContent=text;s.className='status '+klasse;}
function wann(e){
  if(e.uhr)return e.uhr+' Uhr';
  const v=e.vor;
  return v<60?'vor '+v+' s':v<3600?'vor '+Math.floor(v/60)+' min':'vor '+Math.floor(v/3600)+' h';
}
function status(){
  fetch('/status').then(r=>r.json()).then(d=>{
    const alarm=d.verbunden&&d.zustand==2;
    if(d.verbunden)zeige(namen[d.zustand]||'?',klassen[d.zustand]||'');
    else zeige('Keine Verbindung zur Anlage','weg');
    const k=$('knopf');
    k.textContent=alarm?'Alarm ausschalten':'Freischalten';
    k.className=alarm?'aus':'';
    $('klingelbox').innerHTML=d.klingel?'<div class="klingel">Es hat geklingelt</div>':'';
    const l=$('liste');l.innerHTML='';
    if(!d.ereignisse.length){const li=document.createElement('li');li.textContent='Noch nichts passiert';l.append(li);}
    d.ereignisse.forEach(e=>{
      const li=document.createElement('li'),t=document.createElement('time'),s=document.createElement('span');
      t.textContent=wann(e);s.textContent=e.text;li.append(t,s);l.append(li);
    });
  }).catch(()=>zeige('Dashboard nicht erreichbar','weg'));
}
setInterval(status,1500);status();

$('freiform').onsubmit=ev=>{
  ev.preventDefault();
  const m=$('meldung');
  fetch('/freigeben',{method:'POST',
    headers:{'Content-Type':'application/x-www-form-urlencoded'},
    body:'pw='+encodeURIComponent($('pw').value)})
  .then(r=>r.text()).then(t=>{m.textContent=t;status();})
  .catch(()=>{m.textContent='Dashboard nicht erreichbar';});
};

// Kamera-Einstellungen
function kameraZeigen(k){
  const a=$('aufl');
  if(!a.options.length)k.namen.forEach((n,i)=>{if(i<=k.max)a.add(new Option(n,i));});
  a.value=k.aufloesung;$('qual').value=k.qualitaet;$('qwert').textContent=k.qualitaet;$('dreh').checked=k.gedreht;
}
function kameraSenden(){
  const body='aufloesung='+$('aufl').value+'&qualitaet='+$('qual').value+'&gedreht='+($('dreh').checked?1:0);
  fetch('/kamera',{method:'POST',headers:{'Content-Type':'application/x-www-form-urlencoded'},body:body})
  .then(r=>r.json()).then(kameraZeigen);
}
fetch('/kamera').then(r=>r.json()).then(kameraZeigen);
$('aufl').onchange=kameraSenden;
$('qual').onchange=kameraSenden;
$('dreh').onchange=kameraSenden;
$('qual').oninput=()=>{$('qwert').textContent=$('qual').value;};
</script></body></html>
)HTML";

void handleRoot() {
  server.send_P(200, "text/html", SEITE);
}

// Einzelbild - fuer Browser, die nicht streamen koennen, und als Rueckfall
void handleCapture() {
  camera_fb_t *fb = esp_camera_fb_get();
  if (!fb) {
    server.send(500, "text/plain", "Kein Bild");
    return;
  }
  server.sendHeader("Cache-Control", "no-store");
  server.setContentLength(fb->len);
  server.send(200, "image/jpeg", "");
  server.sendContent((const char *)fb->buf, fb->len);
  esp_camera_fb_return(fb);
}

void handleStatus() {
  String json = "{\"zustand\":" + String(anlagenZustand) +
                ",\"verbunden\":" + (hauptknotenVerbunden() ? "true" : "false") +
                ",\"klingel\":" + (klingelAktiv ? "true" : "false") +
                ",\"ereignisse\":[";
  // neuestes zuerst
  for (uint8_t k = 0; k < ereignisAnzahl; k++) {
    const Ereignis &e = ereignisse[(ereignisSchreib + EREIGNIS_MAX - 1 - k) % EREIGNIS_MAX];
    char uhr[8] = "";
    if (e.zeit) uhrzeitText(e.zeit, uhr, sizeof(uhr));
    if (k) json += ",";
    json += "{\"vor\":" + String((millis() - e.ms) / 1000) +
            ",\"uhr\":\"" + uhr + "\",\"text\":\"" + e.text + "\"}";
  }
  json += "]}";
  server.send(200, "application/json", json);
}

// Wie am Tastenfeld: Nach PW_MAX_FEHLVERSUCHE falschen Passwoertern ist das
// Freischalten PW_SPERRE_MS lang gesperrt. Ohne Sperre liesse sich das
// Passwort aus dem WLAN heraus beliebig schnell durchprobieren.
// Das Passwort kommt per POST, damit es nicht in der Adresszeile und im
// Browserverlauf landet.
void handleFreigeben() {
  if (pwGesperrt && millis() - pwGesperrtSeit < PW_SPERRE_MS) {
    server.send(429, "text/plain", "Zu viele Fehlversuche - bitte spaeter erneut");
    return;
  }
  pwGesperrt = false;

  if (server.arg("pw") != DASHBOARD_PW) {
    ereignisMerken("Falsches Dashboard-Passwort");
    if (++pwFehlversuche >= PW_MAX_FEHLVERSUCHE) {
      pwGesperrt     = true;
      pwGesperrtSeit = millis();
      pwFehlversuche = 0;
      ereignisMerken("Freischalten im Dashboard gesperrt");
    }
    server.send(403, "text/plain", "Passwort falsch");
    return;
  }
  pwFehlversuche = 0;

  // Waehrend ALARM schaltet der Hauptknoten nur den Alarm aus, sonst gibt er frei
  bool alarm = hauptknotenVerbunden() && anlagenZustand == 2;
  hauptLink.println("FREI");
  klingelAktiv = false;
  ereignisMerken(alarm ? "Alarm im Dashboard ausgeschaltet" : "Im Dashboard freigeschaltet");

  if (!hauptknotenVerbunden()) {
    server.send(503, "text/plain", "Gesendet - aber keine Verbindung zur Anlage");
  } else if (alarm) {
    server.send(200, "text/plain", "Alarm wird ausgeschaltet - nochmal druecken gibt frei");
  } else {
    server.send(200, "text/plain", "Freigabe gesendet");
  }
}

void kameraJson() {
  String json = "{\"aufloesung\":" + String(aufloesung) +
                ",\"qualitaet\":" + String(qualitaet) +
                ",\"gedreht\":" + (gedreht ? "true" : "false") +
                ",\"max\":" + String(aufloesungMax) +
                ",\"namen\":[";
  for (uint8_t i = 0; i < AUFLOESUNG_ANZAHL; i++) {
    if (i) json += ",";
    json += "\"";
    json += AUFLOESUNGEN[i].name;
    json += "\"";
  }
  json += "]}";
  server.send(200, "application/json", json);
}

// GET: aktuelle Einstellungen. POST: aendern, anwenden, im Flash speichern.
void handleKamera() {
  if (server.method() == HTTP_POST) {
    if (server.hasArg("aufloesung")) {
      long v = server.arg("aufloesung").toInt();
      if (v < 0) v = 0;
      if (v > aufloesungMax) v = aufloesungMax;
      aufloesung = v;
    }
    if (server.hasArg("qualitaet")) {
      long v = server.arg("qualitaet").toInt();
      if (v < 10) v = 10;
      if (v > 40) v = 40;
      qualitaet = v;
    }
    if (server.hasArg("gedreht")) gedreht = (server.arg("gedreht") == "1");
    kameraEinstellen();
    einstellungenSpeichern();
    Serial.printf("Kamera: %s, Kompression %d%s\n", AUFLOESUNGEN[aufloesung].name,
                  qualitaet, gedreht ? ", gedreht" : "");
  }
  kameraJson();
}

// ---------- Setup ----------
void setup() {
  Serial.begin(115200);
  delay(300);
  Serial.println("\nKameraknoten startet");

  pinMode(PIN_KLINGEL, INPUT_PULLUP);
  hauptLink.begin(9600, SERIAL_8N1, PIN_LINK_RX, PIN_LINK_TX);

  einstellungenLaden();
  if (!kameraStarten()) {
    Serial.println("Kamera laesst sich nicht starten - Neustart in 5 s");
    delay(5000);
    ESP.restart();
  }

  WiFi.mode(WIFI_STA);
  if (!wlanVerbinden()) {
    Serial.println("Noch kein WLAN - Dashboard vorerst nicht erreichbar, Klingel geht trotzdem");
  }

  server.on("/", handleRoot);
  server.on("/capture", handleCapture);
  server.on("/status", handleStatus);
  server.on("/freigeben", HTTP_POST, handleFreigeben);
  server.on("/kamera", handleKamera);
  server.begin();
  streamStarten();
  Serial.println("Webserver laeuft");

  if (pushAktiv()) {
    pushWarteschlange = xQueueCreate(5, sizeof(uint8_t));
    xTaskCreate(pushAufgabe, "push", 16384, NULL, 1, NULL);
    Serial.printf("Push aktiv:%s%s\n", NTFY_THEMA[0] ? " ntfy" : "",
                  (TELEGRAM_TOKEN[0] && TELEGRAM_CHAT[0]) ? " Telegram" : "");
  }

  ereignisMerken("Kameraknoten gestartet");
  wlanBedienen();   // feste IP, Uhrzeit, Adresse anzeigen - sobald das WLAN steht
}

// ---------- Loop ----------
void loop() {
  server.handleClient();
  linkBedienen();
  wlanBedienen();
  verbindungUeberwachen();
  klingelBedienen();
}
