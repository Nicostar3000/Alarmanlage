/*
  Alarmanlage - Kameraknoten
  ESP32-CAM (AI-Thinker) mit Webdashboard, Live-Bild, Klingelknopf und
  Push-Meldungen.

  Aufgaben:
    - Live-Bild im Browser; Aufloesung und Kompression im Dashboard einstellbar
    - Klingelknopf: Ding-Dong am Hauptknoten, Meldung im Dashboard, Push
    - Freischalten bzw. Alarm ausschalten aus der Ferne ueber das Dashboard
    - Anlage einstellen: PIN am Tastenfeld, Freigabe- und Alarmdauer, Test-Push
    - Ereignisliste (Klingel, Alarm, Freigabe, Verbindung)
    - Push-Meldungen mit Foto ueber ntfy (App "ntfy" fuers Handy)

  Der ESP32-CAM ist NICHT fuer den Alarm zustaendig. Die Alarmlogik liegt
  komplett im ESP8266, damit die Anlage auch ohne Router und Internet
  weiterlaeuft. Dieses Board ist reiner Komfort.

  Verbindung zum ESP8266 (zwei Draehte plus GND):
    ESP32-CAM GPIO14 (TX) --> ESP8266 D3 (GPIO0, RX)
    ESP32-CAM GPIO13 (RX) <-- ESP8266 D4 (GPIO2, TX)
    GND beider Boards verbinden - an der Kamera NUR den GND neben 5V

  Protokoll (Textzeilen, 9600 Baud):
    CAM -> ESP8266 : FREI                   Freigabe aus dem Dashboard
                     KLINGEL                Klingelknopf wurde gedrueckt
                     IP:x.x.x.x             Adresse des Dashboards, alle 10 s
                     EINST?                 bitte Zeiten melden
                     ZEITEN:min,max,alarm   neue Zeiten in Sekunden
                     PIN:xxxx               neue PIN fuers Tastenfeld
    ESP8266 -> CAM : Z:0/1/2                Zustand SCHARF/FREI/ALARM
                     E:min,max,alarm        geltende Zeiten
                     PIN:OK / PIN:FEHLER    Antwort auf PIN:xxxx

  Die PIN kennt nur der Hauptknoten. Das Dashboard kann sie setzen, aber
  nicht auslesen.

  Board in der IDE: "AI Thinker ESP32-CAM"
  Partition Scheme: "Huge APP (3MB No OTA/1MB SPIFFS)"
  Keine zusaetzlichen Bibliotheken noetig - alles steckt im ESP32-Boardpaket.
  Zum Sketch gehoeren im selben Ordner:
    stream.cpp      - Live-Bild
    zugangsdaten.h  - WLAN, Dashboard-Passwort, Push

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
#include <esp_system.h>

// ---------- Anpassen ----------
// WLAN_SSID, WLAN_PASSWORT, DASHBOARD_PW und NTFY_THEMA stehen in
// zugangsdaten.h - alle Geheimnisse an einer Stelle.
#include "zugangsdaten.h"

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

// WLAN-Sendeleistung. Weniger Leistung = kleinere Stromspitzen beim Senden
// und damit weniger "Neustart (Unterspannung)" - aber auch weniger
// Reichweite. Der ESP32 sendet ab Werk mit WIFI_POWER_19_5dBm.
// Weitere Stufen: WIFI_POWER_17dBm, WIFI_POWER_15dBm, WIFI_POWER_13dBm,
// WIFI_POWER_11dBm, WIFI_POWER_8_5dBm. Steht oben rechts im Bild "schwach",
// eine Stufe hoeher; kommt weiter Unterspannung, eine Stufe niedriger.
const wifi_power_t WLAN_SENDELEISTUNG = WIFI_POWER_13dBm;

// ntfy-Meldungen bei Klingel (mit Foto), Alarm (mit Foto) und wenn der
// Hauptknoten nicht mehr erreichbar ist. Einrichtung siehe Projektdokumentation.
// Das Thema (NTFY_THEMA) steht in zugangsdaten.h.
const char* NTFY_SERVER = "https://ntfy.sh";
const unsigned long PUSH_KLINGEL_PAUSE_MS = 15000;  // hoechstens eine Klingel-Meldung pro 15 s

// Zeitzone fuer die Uhrzeit in Ereignisliste und Push (Deutschland, mit Sommerzeit)
const char* ZEITZONE = "CET-1CEST,M3.5.0,M10.5.0/3";
// ------------------------------

const unsigned long IP_MELDEN_MS     = 10000;  // IP regelmaessig melden, falls der ESP8266 spaeter startet
const unsigned long LINK_TIMEOUT_MS  = 6000;   // so lange keine Zustandsmeldung (kommt alle 2 s) = Hauptknoten weg
const unsigned long KAMERA_HAENGT_MS = 15000;  // so lange auf ein Bild warten = Kamera haengt
const uint8_t       KAMERA_MAX_FEHLER = 3;     // so viele Bildabrufe in Folge ohne Bild = Kamera haengt
const unsigned long WLAN_NEU_MS      = 15000;  // ohne WLAN: so oft selbst einen neuen Verbindungsversuch starten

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

// Stream, Einzelbild und Push holen ihre Bilder aus verschiedenen Tasks, das
// Dashboard stellt die Kamera aus loop() um. Die Sperre laesst immer nur
// einen davon an die Kamera - siehe bildHolen() und kameraEinstellen().
SemaphoreHandle_t kameraSperre = NULL;

// Kamera-Waechter: bildHolen() zaehlt Abrufe ohne Bild in Folge und merkt
// sich, seit wann es auf ein Bild wartet - siehe kameraUeberwachen().
volatile uint8_t       kameraFehler   = 0;
volatile unsigned long bildWartetSeit = 0;   // 0 = wartet gerade nicht

// Ueberlebt ESP.restart(), damit nach einem Neustart durch den Waechter der
// Grund in der Ereignisliste steht. Nach "Strom an" steht hier Zufall -
// deshalb zaehlt nur genau diese Marke.
RTC_NOINIT_ATTR uint32_t neustartMarke;
const uint32_t MARKE_KAMERA_HING = 0x4B414D48;

// WLAN: Grund der letzten Trennung. Setzt der WLAN-Task, ausgewertet wird er
// in wlanBedienen() - die Ereignisliste wird nur aus loop() beschrieben.
volatile uint8_t wlanTrennGrund = 0;
int8_t           wlanSignal     = 0;   // zuletzt gemessene Signalstaerke in dBm, 0 = unbekannt

// Zustand der Anlage, wie ihn der Hauptknoten meldet
uint8_t       anlagenZustand        = 0;      // 0 SCHARF, 1 FREI, 2 ALARM
bool          zustandBekannt        = false;  // schon eine gueltige Meldung bekommen
unsigned long letzteZustandsMeldung = 0;
char          linkPuffer[33];
uint8_t       linkLaenge            = 0;

// Zeiten der Anlage, wie sie der Hauptknoten meldet (E:...)
bool     anlageZeitenBekannt = false;
uint16_t anlageFreigabeS     = 0;
uint16_t anlageFreigabeMaxS  = 0;
uint16_t anlageAlarmS        = 0;
uint8_t  anlageZeitenStand   = 0;   // zaehlt bei jeder E:-Zeile hoch - so merkt das Dashboard die Antwort
int8_t   pinAntwort          = 0;   // 1 = PIN:OK, -1 = PIN:FEHLER, 0 = noch keine

// Klingel
bool          klingelAktiv = false;
unsigned long klingelZeit  = 0;

// Sperre fuers Dashboard-Passwort
uint8_t       pwFehlversuche = 0;
bool          pwGesperrt     = false;
unsigned long pwGesperrtSeit = 0;

// Kamera-Einstellungen, werden im Flash gespeichert. 160 x 120 gibt es
// absichtlich nicht mehr: Darauf ist niemand zu erkennen, und beim
// Umstellen darauf ist die Kamera abgestuerzt.
struct Aufloesung { framesize_t groesse; const char *name; };
const Aufloesung AUFLOESUNGEN[] = {
  { FRAMESIZE_QVGA,  "320 x 240" },
  { FRAMESIZE_CIF,   "400 x 296" },
  { FRAMESIZE_VGA,   "640 x 480" },
  { FRAMESIZE_SVGA,  "800 x 600" },
  { FRAMESIZE_XGA,   "1024 x 768" },
  { FRAMESIZE_HD,    "1280 x 720" },
  { FRAMESIZE_SXGA,  "1280 x 1024" },
  { FRAMESIZE_UXGA,  "1600 x 1200" },
};
const uint8_t AUFLOESUNG_ANZAHL     = sizeof(AUFLOESUNGEN) / sizeof(AUFLOESUNGEN[0]);
const uint8_t AUFLOESUNG_STANDARD   = 2;   // 640 x 480
const uint8_t AUFLOESUNG_OHNE_PSRAM = 3;   // ohne PSRAM hoechstens 800 x 600
const uint8_t QUALITAET_STANDARD    = 12;  // JPEG: 10 = beste Qualitaet, 40 = kleinste Datei

uint8_t aufloesungMax = AUFLOESUNG_ANZAHL - 1;   // ohne PSRAM weniger, siehe kameraStarten()
uint8_t aufloesung    = AUFLOESUNG_STANDARD;     // Stelle in AUFLOESUNGEN
uint8_t qualitaet     = QUALITAET_STANDARD;
bool    gedreht       = false;

// Ereignisliste fuers Dashboard (Ringpuffer, die letzten 10)
struct Ereignis { unsigned long ms; time_t zeit; char text[64]; };
const uint8_t EREIGNIS_MAX = 10;
Ereignis ereignisse[EREIGNIS_MAX];
uint8_t  ereignisAnzahl  = 0;
uint8_t  ereignisSchreib = 0;   // hier kommt das naechste hin

// Push-Meldungen laufen in einem eigenen Task: Eine verschluesselte
// Verbindung aufzubauen und ein Foto hochzuladen dauert ein paar Sekunden,
// und so lange sollen Klingel, Dashboard und Verbindung nicht stehen.
enum PushArt { PUSH_KLINGEL, PUSH_ALARM, PUSH_VERBINDUNG, PUSH_TEST };
QueueHandle_t pushWarteschlange = NULL;

// Ergebnis einer Push-Meldung, vom Push-Task zurueck an loop(). Die
// Ereignisliste wird nur aus loop() heraus beschrieben.
// code: HTTP-Status von ntfy (200 = gesendet), 0 = kein WLAN, negativ = keine Verbindung.
struct PushErgebnis { uint8_t art; int code; };
QueueHandle_t pushErgebnisse = NULL;

bool pushOk(int code) { return code >= 200 && code < 300; }

// ---------- Hilfsfunktionen ----------
bool zeitBekannt() {
  return time(nullptr) > 1700000000;   // NTP hat geantwortet
}

void uhrzeitText(time_t t, char *ziel, size_t laenge) {
  struct tm zeit;
  localtime_r(&t, &zeit);
  strftime(ziel, laenge, "%H:%M", &zeit);
}

// Text fuer eine URL aufbereiten (Leerzeichen, Umlaute, Sonderzeichen)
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
// Ein Bild von der Kamera, aus jedem Task heraus. Zurueckgeben mit
// esp_camera_fb_return(), sobald es verschickt ist. Zaehlt nebenbei fuer
// kameraUeberwachen() mit, ob die Kamera noch Bilder liefert.
camera_fb_t *bildHolen() {
  if (xSemaphoreTake(kameraSperre, pdMS_TO_TICKS(KAMERA_HAENGT_MS)) != pdTRUE) return NULL;
  bildWartetSeit = millis() | 1;   // nie 0 - 0 heisst "wartet gerade nicht"
  camera_fb_t *fb = esp_camera_fb_get();
  bildWartetSeit = 0;
  xSemaphoreGive(kameraSperre);

  if (fb)                                    kameraFehler = 0;
  else if (kameraFehler < KAMERA_MAX_FEHLER) kameraFehler = kameraFehler + 1;
  return fb;
}

// Haengt die Kamera, hilft nur ein Neustart des Kameraknotens. Die
// Alarmanlage selbst laeuft auf dem Hauptknoten ungestoert weiter. Nach dem
// Neustart steht "Kamera hing" in der Ereignisliste.
void kameraUeberwachen() {
  unsigned long seit = bildWartetSeit;
  bool haengt = seit && millis() - seit > KAMERA_HAENGT_MS;
  if (!haengt && kameraFehler < KAMERA_MAX_FEHLER) return;

  Serial.println("Kamera liefert keine Bilder mehr - Neustart");
  neustartMarke = MARKE_KAMERA_HING;
  delay(100);
  ESP.restart();
}

void kameraEinstellen() {
  if (aufloesung > aufloesungMax) aufloesung = aufloesungMax;
  qualitaet = constrain(qualitaet, 10, 40);

  sensor_t *s = esp_camera_sensor_get();
  if (!s) return;
  // Waehrend der Sensor umgestellt wird, holt kein anderer Task ein Bild.
  // Die Bildgroesse nur bei einer echten Aenderung setzen - dabei wird der
  // Sensor neu eingerichtet, das soll nicht bei jedem Regler-Schieben passieren.
  // Haengt die Kamera, startet kameraUeberwachen() gleich neu; gespeichert
  // ist die Einstellung dann schon und gilt nach dem Neustart.
  if (xSemaphoreTake(kameraSperre, pdMS_TO_TICKS(KAMERA_HAENGT_MS)) != pdTRUE) return;
  if (s->status.framesize != AUFLOESUNGEN[aufloesung].groesse) {
    s->set_framesize(s, AUFLOESUNGEN[aufloesung].groesse);
  }
  s->set_quality(s, qualitaet);
  s->set_vflip(s, gedreht ? 1 : 0);     // 180 Grad = senkrecht und waagerecht spiegeln
  s->set_hmirror(s, gedreht ? 1 : 0);
  xSemaphoreGive(kameraSperre);
}

void kameraStandard() {
  aufloesung = AUFLOESUNG_STANDARD;
  qualitaet  = QUALITAET_STANDARD;
}

// Gespeichert wird die Bildgroesse selbst, nicht ihre Stelle in der Liste -
// so passt der Wert auch dann noch, wenn sich die Liste aendert. Eine
// Groesse, die es nicht (mehr) gibt, wird zum Standard.
void einstellungenLaden() {
  einstellungen.begin("kamera", false);
  uint8_t groesse = einstellungen.getUChar("groesse", AUFLOESUNGEN[AUFLOESUNG_STANDARD].groesse);
  qualitaet = einstellungen.getUChar("qualitaet", QUALITAET_STANDARD);
  gedreht   = einstellungen.getBool("gedreht", false);
  einstellungen.end();

  aufloesung = AUFLOESUNG_STANDARD;
  for (uint8_t i = 0; i < AUFLOESUNG_ANZAHL; i++) {
    if (AUFLOESUNGEN[i].groesse == groesse) aufloesung = i;
  }
}

void einstellungenSpeichern() {
  einstellungen.begin("kamera", false);
  einstellungen.putUChar("groesse", AUFLOESUNGEN[aufloesung].groesse);
  einstellungen.putUChar("qualitaet", qualitaet);
  einstellungen.putBool("gedreht", gedreht);
  einstellungen.end();
}

// Warum der Kameraknoten zuletzt neu gestartet ist - NULL bei einem
// normalen Start (Strom an, Reset-Taste, Upload).
const char *absturzGrund() {
  bool kameraHing = (neustartMarke == MARKE_KAMERA_HING);
  neustartMarke = 0;
  switch (esp_reset_reason()) {
    case ESP_RST_SW:       return kameraHing ? "Kamera hing" : NULL;
    case ESP_RST_PANIC:    return "Absturz";
    case ESP_RST_INT_WDT:
    case ESP_RST_TASK_WDT:
    case ESP_RST_WDT:      return "Watchdog";
    case ESP_RST_BROWNOUT: return "Unterspannung";
    default:               return NULL;
  }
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
    aufloesungMax       = AUFLOESUNG_OHNE_PSRAM;
  }

  esp_err_t err = esp_camera_init(&config);
  if (err != ESP_OK) {
    Serial.printf("Kamera-Fehler 0x%x\n", err);
    return false;
  }
  kameraEinstellen();
  return true;
}

// ---------- Push-Meldungen (ntfy) ----------
bool pushAktiv() { return NTFY_THEMA[0] != '\0'; }

// Aus loop() aufrufen - kehrt sofort zurueck, gesendet wird im Push-Task
void pushAusloesen(PushArt art) {
  if (!pushWarteschlange) return;
  uint8_t a = art;
  xQueueSend(pushWarteschlange, &a, 0);   // Warteschlange voll: Meldung verwerfen statt warten
}

// Mit Foto wird das Bild per PUT hochgeladen und der Text als Parameter
// angehaengt, ohne Foto ist der Text der Inhalt. Antippen der Meldung
// oeffnet das Dashboard (klappt im eigenen WLAN).
// Rueckgabe: HTTP-Statuscode (200 = gesendet), negativ = keine Verbindung.
int ntfySenden(const char *titel, const char *text, const char *tags, uint8_t prio,
               const uint8_t *bild, size_t bildLaenge) {
  WiFiClientSecure client;
  client.setInsecure();   // Zertifikat wird nicht geprueft - siehe "Grenzen" in der Doku
  HTTPClient http;

  String dashboard = String("http://") + WiFi.localIP().toString();
  String url = String(NTFY_SERVER) + "/" + NTFY_THEMA +
               "?title=" + urlKodiert(titel) + "&tags=" + tags + "&priority=" + String(prio) +
               "&click=" + urlKodiert(dashboard.c_str());
  if (bild) url += "&filename=bild.jpg&message=" + urlKodiert(text);

  if (!http.begin(client, url)) return -1;
  http.setTimeout(15000);
  int code = bild ? http.PUT((uint8_t *)bild, bildLaenge)
                  : http.POST((uint8_t *)text, strlen(text));
  http.end();
  return code;
}

void pushAufgabe(void *parameter) {
  uint8_t art;
  for (;;) {
    if (xQueueReceive(pushWarteschlange, &art, portMAX_DELAY) != pdTRUE) continue;

    PushErgebnis ergebnis = { art, 0 };
    if (WiFi.status() != WL_CONNECTED) {
      Serial.println("Push: kein WLAN - Meldung verworfen");
      xQueueSend(pushErgebnisse, &ergebnis, 0);
      continue;
    }

    // tags = Symbol in der ntfy-App, prio 5 = dringend (lauter, laenger)
    const char *titel;
    const char *text;
    const char *tags;
    uint8_t     prio;
    bool        mitFoto = true;
    switch (art) {
      case PUSH_KLINGEL:
        titel = "Es hat geklingelt"; text = "Jemand steht vor der Tür.";
        tags = "bell"; prio = 4;
        break;
      case PUSH_ALARM:
        titel = "ALARM"; text = "Die Alarmanlage hat ausgelöst.";
        tags = "rotating_light"; prio = 5;
        break;
      case PUSH_TEST:
        titel = "Test"; text = "Push-Meldungen der Alarmanlage funktionieren.";
        tags = "white_check_mark"; prio = 3;
        break;
      default:
        titel = "Alarmanlage nicht erreichbar";
        text  = "Der Kameraknoten bekommt keine Meldungen mehr vom Hauptknoten.";
        tags = "warning"; prio = 4; mitFoto = false;
        break;
    }

    // Uhrzeit anhaengen. Den Link zum Dashboard traegt die Meldung selbst:
    // Antippen oeffnet es (im eigenen WLAN).
    char zeile[160];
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
      camera_fb_t *fb = bildHolen();
      if (fb) {
        bild = (uint8_t *)(psramFound() ? ps_malloc(fb->len) : malloc(fb->len));
        if (bild) {
          memcpy(bild, fb->buf, fb->len);
          bildLaenge = fb->len;
        }
        esp_camera_fb_return(fb);
      }
    }

    ergebnis.code = ntfySenden(titel, zeile, tags, prio, bild, bildLaenge);
    if (pushOk(ergebnis.code)) Serial.println("Push ntfy: gesendet");
    else                       Serial.printf("Push ntfy: FEHLER (%d)\n", ergebnis.code);
    free(bild);
    xQueueSend(pushErgebnisse, &ergebnis, 0);
  }
}

// In loop(): Ergebnisse aus dem Push-Task in die Ereignisliste. Normale
// Meldungen nur bei einem Fehler, den Test-Push immer.
void pushErgebnisseAuswerten() {
  if (!pushErgebnisse) return;
  PushErgebnis e;
  while (xQueueReceive(pushErgebnisse, &e, 0) == pdTRUE) {
    bool ok = pushOk(e.code);
    if (e.art != PUSH_TEST && ok) continue;

    // Code 0 = kein WLAN, negativ = ntfy.sh nicht erreichbar, 429 = zu viele Meldungen
    const char *was = e.art == PUSH_TEST ? "Test-Push" : "Push";
    char text[64];
    if (ok)                snprintf(text, sizeof(text), "%s: ntfy ok", was);
    else if (e.code == 0)  snprintf(text, sizeof(text), "%s: ntfy FEHLER (kein WLAN)", was);
    else                   snprintf(text, sizeof(text), "%s: ntfy FEHLER (Code %d)", was, e.code);
    ereignisMerken(text);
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

void linkZeileAuswerten(const char *zeile) {
  // Nur "Z:0" bis "Z:2" annehmen. Stoerungen auf der Leitung duerfen weder
  // einen falschen Zustand anzeigen noch als Lebenszeichen gelten.
  if (strlen(zeile) == 3 && zeile[0] == 'Z' && zeile[1] == ':' &&
      zeile[2] >= '0' && zeile[2] <= '2') {
    zustandUebernehmen(zeile[2] - '0');
    return;
  }
  unsigned int mind, hoechst, alarm;
  if (sscanf(zeile, "E:%u,%u,%u", &mind, &hoechst, &alarm) == 3) {
    anlageFreigabeS     = mind;
    anlageFreigabeMaxS  = hoechst;
    anlageAlarmS        = alarm;
    anlageZeitenBekannt = true;
    anlageZeitenStand++;
  } else if (strcmp(zeile, "PIN:OK") == 0) {
    pinAntwort = 1;
  } else if (strcmp(zeile, "PIN:FEHLER") == 0) {
    pinAntwort = -1;
  }
}

void linkBedienen() {
  while (hauptLink.available()) {
    char c = hauptLink.read();
    if (c == '\n') {
      linkPuffer[linkLaenge] = '\0';
      if (linkLaenge > 0) linkZeileAuswerten(linkPuffer);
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
  } else if (!warVerbunden && verbunden) {
    hauptLink.println("EINST?");   // Zeiten fuers Dashboard abfragen
    if (verlustGemeldet) {
      ereignisMerken("Hauptknoten wieder erreichbar");
      verlustGemeldet = false;
    }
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
// Wartet bis zu 20 s auf das WLAN. Energiesparen bleibt aus: Mit ihm legt
// sich das Funkmodul zwischendurch schlafen, der Stream stockt und reisst
// nach einer Weile ab - das Espressif-Beispiel "CameraWebServer" schaltet
// es aus demselben Grund ab. Die Sendeleistung laesst sich erst setzen,
// wenn das WLAN laeuft, also nach WiFi.begin().
bool wlanVerbinden() {
  WiFi.begin(WLAN_SSID, WLAN_PASSWORT);
  WiFi.setSleep(false);
  WiFi.setTxPower(WLAN_SENDELEISTUNG);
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

// Laeuft im WLAN-Task, nicht in loop() - deshalb nur den Grund merken
void wlanGetrennt(WiFiEvent_t ereignis, WiFiEventInfo_t info) {
  wlanTrennGrund = info.wifi_sta_disconnected.reason;
}

// Die haeufigsten Gruende, aus denen ein WLAN bzw. Hotspot die Verbindung trennt
const char *trennGrundText(uint8_t grund) {
  switch (grund) {
    case 200:                    return "Signal verloren";
    case 201: case 210:
    case 211: case 212:          return "Hotspot nicht gefunden";
    case 3:                      return "Hotspot hat getrennt";
    case 4:                      return "wegen Inaktivität getrennt";
    case 2:                      return "Anmeldung abgelaufen";
    case 5:                      return "Hotspot voll";
    case 15: case 202: case 204: return "Anmeldung fehlgeschlagen";
    default:                     return "getrennt";
  }
}

// Kuemmert sich auch um den Fall, dass das WLAN erst nach setup() steht.
// Nach einer Trennung steht der Grund in der Ereignisliste, und steht die
// Verbindung nach WLAN_NEU_MS nicht wieder, wird nachgeholfen - von allein
// verbindet der ESP32 nicht nach jedem Grund neu.
void wlanBedienen() {
  static bool          verbunden        = false;
  static bool          ersteVerbindung  = true;
  static bool          mdnsLaeuft       = false;
  static unsigned long letzteIpMeldung  = 0;
  static unsigned long letzteMessung    = 0;
  static unsigned long getrenntSeit     = 0;   // 0 = nicht getrennt
  static bool          trennungGemeldet = false;
  static unsigned long letzterVersuch   = 0;

  bool jetztVerbunden = (WiFi.status() == WL_CONNECTED);

  // Beim ersten Verbinden - egal wann - feste IP und Uhrzeit einrichten
  if (jetztVerbunden && ersteVerbindung) {
    ersteVerbindung = false;
    if (FESTE_IP_NUTZEN) {
      festeIpUebernehmen();
      jetztVerbunden = (WiFi.status() == WL_CONNECTED);
    }
    configTzTime(ZEITZONE, "pool.ntp.org", "time.nist.gov");
    wlanTrennGrund = 0;   // die Trennung beim Wechsel auf die feste IP zaehlt nicht
  }

  if (jetztVerbunden && millis() - letzteMessung >= 2000) {
    letzteMessung = millis();
    wlanSignal    = WiFi.RSSI();
  }

  // Trennung: Der Grund kommt aus dem WLAN-Task, eventuell einen Moment nach
  // dem Statuswechsel - deshalb bis zu 1 s auf ihn warten.
  if (verbunden && !jetztVerbunden) {
    getrenntSeit     = millis();
    letzterVersuch   = getrenntSeit;
    trennungGemeldet = false;
  }
  if (getrenntSeit && !trennungGemeldet &&
      (wlanTrennGrund || jetztVerbunden || millis() - getrenntSeit > 1000)) {
    trennungGemeldet = true;
    unsigned grund = wlanTrennGrund;
    char text[64];
    if (wlanSignal) snprintf(text, sizeof(text), "WLAN weg: %s (%u), zuletzt %d dBm", trennGrundText(grund), grund, wlanSignal);
    else            snprintf(text, sizeof(text), "WLAN weg: %s (%u)", trennGrundText(grund), grund);
    ereignisMerken(text);
  }
  if (!jetztVerbunden && millis() - letzterVersuch >= WLAN_NEU_MS) {
    letzterVersuch = millis();
    Serial.println("WLAN: neuer Verbindungsversuch");
    WiFi.reconnect();
  }
  if (jetztVerbunden && getrenntSeit) {
    char text[64];
    snprintf(text, sizeof(text), "WLAN wieder da nach %lu s", (millis() - getrenntSeit) / 1000);
    ereignisMerken(text);
    getrenntSeit   = 0;
    wlanTrennGrund = 0;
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
.bildrahmen img:not([src]){visibility:hidden}
.marke{position:absolute;top:8px;left:8px;font-size:12px;padding:2px 8px;border-radius:999px;background:rgba(0,0,0,.6);color:#fff}
.marke.rechts{left:auto;right:8px}
.marke:empty{display:none}
.ruhe{position:absolute;inset:0;display:flex;flex-direction:column;align-items:center;justify-content:center;gap:12px;padding:16px;text-align:center;color:var(--leise)}
.ruhe[hidden]{display:none}
.leiste{display:flex;justify-content:space-between;gap:8px;margin-top:8px}
.umschalter{display:flex;border:1px solid var(--rand);border-radius:8px;overflow:hidden}
.umschalter button,button.zweit{background:var(--feld);font-weight:500;padding:8px 12px}
.umschalter button{border-radius:0}
.umschalter button.aktiv{background:var(--blau);font-weight:600}
button.zweit{border:1px solid var(--rand)}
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
h3{font-size:14px;font-weight:600;margin:18px 0 4px}
.zahlen{display:grid;grid-template-columns:repeat(3,1fr);gap:8px}
.zahlen.zwei{grid-template-columns:repeat(2,1fr)}
.zahlen label{margin-top:4px}
label input[type=password],label input[type=number]{display:block;width:100%;margin-top:6px}
details button{width:100%;margin-top:10px}
.warnung{color:#ffb340}
</style></head><body><main>
<header><h1>Alarmanlage</h1><span id="status" class="status weg">...</span></header>
<div class="bildrahmen"><img id="bild" alt="Kamerabild"><span id="modus" class="marke"></span><span id="wlan" class="marke rechts"></span>
  <div id="ruhe" class="ruhe">Kamera aus &ndash; geht beim Klingeln von selbst an<button type="button" id="ansehenKnopf">Jetzt ansehen</button></div>
</div>
<div class="leiste">
  <div class="umschalter"><button type="button" id="artLive">Live</button><button type="button" id="artEinzel">Einzelbilder</button></div>
  <button type="button" id="anKnopf" class="zweit">Bild an</button>
</div>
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
<div class="karte"><details id="anlage"><summary>Anlage einstellen</summary>
  <div class="hinweis warnung" id="anlageHinweis"></div>
  <label>Dashboard-Passwort<input id="pw2" type="password" autocomplete="current-password"></label>
  <h3>Freigabe und Alarm</h3>
  <div class="hinweis">Mindestens so lange l&ouml;st nach einer Freigabe nichts aus. Danach wird scharf, sobald der Durchgang 2 s frei ist &ndash; sp&auml;testens nach der H&ouml;chstdauer.</div>
  <div class="zahlen">
    <label>mindestens (s)<input id="mind" type="number" min="1" max="120"></label>
    <label>h&ouml;chstens (s)<input id="hoechst" type="number" min="5" max="600"></label>
    <label>Alarm (s)<input id="alarmd" type="number" min="5" max="600"></label>
  </div>
  <button type="button" id="zeitenKnopf">Zeiten speichern</button>
  <h3>PIN am Tastenfeld</h3>
  <div class="hinweis">4 bis 8 Zeichen aus 0&ndash;9 und A&ndash;D. Die alte PIN wird hier nie angezeigt.</div>
  <div class="zahlen zwei">
    <label>neue PIN<input id="pin1" type="password" autocomplete="new-password" maxlength="8"></label>
    <label>wiederholen<input id="pin2" type="password" autocomplete="new-password" maxlength="8"></label>
  </div>
  <button type="button" id="pinKnopf">PIN &auml;ndern</button>
  <h3>Push-Meldungen</h3>
  <div class="hinweis" id="pushinfo"></div>
  <button type="button" id="pushKnopf">Test-Push senden</button>
  <div class="hinweis" id="meldung2"></div>
</details></div>
</main>
<script>
const $=id=>document.getElementById(id);

// Kamerabild. Es ist aus, bis es klingelt oder Alarm ist - dann geht es von
// selbst an und danach wieder aus. Von Hand eingeschaltet ("Jetzt ansehen",
// "Bild an") bleibt es an, bis man es ausschaltet.
//
// Zwei Arten, umschaltbar und im Browser gemerkt:
//  - Live: Die Seite liest den Stream auf Port 81 selbst. Reisst er ab oder
//    kommt 5 s lang kein neues Bild, verbindet sie sich neu. Bringen zwei
//    Versuche in Folge kein Bild - etwa weil schon ein anderer Browser
//    streamt -, holt sie Einzelbilder und probiert alle 20 s den Stream.
//  - Einzelbilder: das naechste Bild, sobald das vorige da ist. Bei
//    schwachem WLAN oft fluessiger als der Stream.
const bild=$('bild'),modus=$('modus');
let art='live',an=false,vonSelbst=false,lauf=0;   // lauf zaehlt jedes An/Aus - alte Schleifen hoeren dann auf
let abbruch=null,lebenszeichen=0,bilder=0,einzeln=false;
try{art=localStorage.getItem('bildart')||'live';}catch(e){}
function zeigeBild(daten){
  const alt=bild.src;
  einzeln=false;
  bild.src=URL.createObjectURL(new Blob([daten],{type:'image/jpeg'}));
  if(alt.startsWith('blob:'))URL.revokeObjectURL(alt);
  lebenszeichen=Date.now();bilder++;modus.textContent='Live';
}
function kopfEnde(a){for(let i=0;i+3<a.length;i++)if(a[i]==13&&a[i+1]==10&&a[i+2]==13&&a[i+3]==10)return i;return -1;}
// Jedes Bild kommt als "Content-Length: n", Leerzeile, dann n Bytes JPEG
async function live(meinLauf){
  abbruch=new AbortController();lebenszeichen=Date.now();
  const r=await fetch('http://'+location.hostname+':81/stream',{signal:abbruch.signal});
  const leser=r.body.getReader();
  let puf=new Uint8Array(0),laenge=-1;
  for(;;){
    const {done,value}=await leser.read();
    if(done)return;
    const neu=new Uint8Array(puf.length+value.length);neu.set(puf);neu.set(value,puf.length);puf=neu;
    for(;;){
      if(laenge<0){
        const e=kopfEnde(puf);if(e<0)break;
        const m=/Content-Length: *(\d+)/i.exec(new TextDecoder().decode(puf.subarray(0,e)));
        puf=puf.subarray(e+4);laenge=m?+m[1]:-1;
      }else if(puf.length>=laenge){
        if(meinLauf!==lauf)return;
        zeigeBild(puf.slice(0,laenge));puf=puf.subarray(laenge);laenge=-1;
      }else break;
    }
  }
}
setInterval(()=>{if(abbruch&&Date.now()-lebenszeichen>5000)abbruch.abort();},1000);
async function liveHalten(meinLauf){
  let leer=0;   // Versuche in Folge ohne ein einziges Bild
  while(meinLauf===lauf){
    const vorher=bilder;
    try{await live(meinLauf);}catch(e){}
    if(meinLauf!==lauf)return;
    leer=bilder>vorher?0:leer+1;
    if(leer>=2&&!einzeln){einzeln=true;modus.textContent='Einzelbilder';einzelbild();}
    else if(!einzeln)modus.textContent='Verbinde neu ...';
    await new Promise(r=>setTimeout(r,einzeln?20000:1000));
  }
}
function einzelbild(){if(einzeln)bild.src='/capture?t='+Date.now();}
bild.onload=()=>{if(einzeln)setTimeout(einzelbild,50);};
bild.onerror=()=>{if(einzeln)setTimeout(einzelbild,1000);};

function bildAn(selbst){
  if(an)return;
  an=true;vonSelbst=selbst;lauf++;
  $('ruhe').hidden=true;$('anKnopf').textContent='Bild aus';
  if(art==='live'){modus.textContent='Verbinde ...';liveHalten(lauf);}
  else{einzeln=true;modus.textContent='Einzelbilder';einzelbild();}
}
function bildAus(){
  an=false;einzeln=false;lauf++;
  if(abbruch)abbruch.abort();
  if(bild.src.startsWith('blob:'))URL.revokeObjectURL(bild.src);
  bild.removeAttribute('src');modus.textContent='';
  $('ruhe').hidden=false;$('anKnopf').textContent='Bild an';
}
function artWaehlen(neu){
  art=neu;
  try{localStorage.setItem('bildart',art);}catch(e){}
  $('artLive').className=art==='live'?'aktiv':'';
  $('artEinzel').className=art==='einzel'?'aktiv':'';
  if(an){const s=vonSelbst;bildAus();bildAn(s);}
}
$('artLive').onclick=()=>artWaehlen('live');
$('artEinzel').onclick=()=>artWaehlen('einzel');
$('anKnopf').onclick=()=>{if(an)bildAus();else bildAn(false);};
$('ansehenKnopf').onclick=()=>bildAn(false);
artWaehlen(art==='einzel'?'einzel':'live');

// Zustand, Klingel und Ereignisse
const namen=['Scharf','Freigegeben','ALARM'],klassen=['scharf','frei','alarm'];
function zeige(text,klasse){const s=$('status');s.textContent=text;s.className='status '+klasse;}
function wann(e){
  if(e.uhr)return e.uhr+' Uhr';
  const v=e.vor;
  return v<60?'vor '+v+' s':v<3600?'vor '+Math.floor(v/60)+' min':'vor '+Math.floor(v/3600)+' h';
}
let warAnlass=false;   // beim letzten Abruf: Klingel oder Alarm
function status(){
  fetch('/status').then(r=>r.json()).then(d=>{
    const alarm=d.verbunden&&d.zustand==2;
    // Bild beim Klingeln oder Alarm einschalten, danach wieder aus - aber
    // nur, wenn es von selbst angegangen ist
    const anlass=d.klingel||alarm;
    if(anlass&&!warAnlass)bildAn(true);
    if(!anlass&&warAnlass&&an&&vonSelbst)bildAus();
    warAnlass=anlass;
    if(d.verbunden)zeige(namen[d.zustand]||'?',klassen[d.zustand]||'');
    else zeige('Keine Verbindung zur Anlage','weg');
    const k=$('knopf');
    k.textContent=alarm?'Alarm ausschalten':'Freischalten';
    k.className=alarm?'aus':'';
    $('klingelbox').innerHTML=d.klingel?'<div class="klingel">Es hat geklingelt</div>':'';
    $('wlan').textContent=d.rssi?'WLAN '+(d.rssi>=-67?'gut':d.rssi>=-75?'mittel':'schwach')+' ('+d.rssi+' dBm)':'';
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

// Anlage einstellen - alles hier braucht das Dashboard-Passwort
function anlageZeigen(a){
  let h=a.bekannt?'':'Zeiten unbekannt - keine Verbindung zum Hauptknoten. ';
  if(a.standardPw)h+='Achtung: Das Dashboard-Passwort ist noch "geheim" - in zugangsdaten.h bei DASHBOARD_PW ändern!';
  $('anlageHinweis').textContent=h;
  if(a.bekannt){$('mind').value=a.mind;$('hoechst').value=a.hoechst;$('alarmd').value=a.alarm;}
  $('pushinfo').textContent='ntfy: '+(a.ntfy?'eingerichtet':'aus - NTFY_THEMA in zugangsdaten.h eintragen');
}
function anlageLaden(){fetch('/einstellungen').then(r=>r.json()).then(anlageZeigen).catch(()=>{});}
$('anlage').addEventListener('toggle',()=>{if($('anlage').open)anlageLaden();});
function einstellen(pfad,daten){
  const m=$('meldung2');
  daten.pw=$('pw2').value;
  m.textContent='...';
  return fetch(pfad,{method:'POST',headers:{'Content-Type':'application/x-www-form-urlencoded'},
    body:new URLSearchParams(daten).toString()})
  .then(r=>r.text().then(t=>{m.textContent=t;status();return r.ok;}))
  .catch(()=>{m.textContent='Dashboard nicht erreichbar';return false;});
}
$('zeitenKnopf').onclick=()=>{
  const mind=+$('mind').value,hoechst=+$('hoechst').value;
  if(hoechst<mind){$('meldung2').textContent='Die Höchstdauer muss mindestens so lang sein wie die Mindestdauer.';return;}
  einstellen('/zeiten',{mind:mind,hoechst:hoechst,alarm:+$('alarmd').value}).then(anlageLaden);
};
$('pinKnopf').onclick=()=>{
  const p=$('pin1').value.toUpperCase();
  if(p!==$('pin2').value.toUpperCase()){$('meldung2').textContent='Die beiden PINs sind verschieden.';return;}
  if(!/^[0-9A-D]{4,8}$/.test(p)){$('meldung2').textContent='PIN: 4 bis 8 Zeichen, nur 0-9 und A-D.';return;}
  einstellen('/pin',{pin:p}).then(ok=>{if(ok){$('pin1').value='';$('pin2').value='';}});
};
$('pushKnopf').onclick=()=>einstellen('/pushtest',{});
</script></body></html>
)HTML";

void handleRoot() {
  server.send_P(200, "text/html", SEITE);
}

// Einzelbild - fuer die Art "Einzelbilder" und als Rueckfall, wenn der
// Stream nicht geht. Nagle aus wie beim Stream (siehe stream.cpp): Sonst
// wartet das letzte Stueck jedes Bildes oft bis zu 200 ms auf den Browser.
void handleCapture() {
  camera_fb_t *fb = bildHolen();
  if (!fb) {
    server.send(500, "text/plain", "Kein Bild");
    return;
  }
  server.client().setNoDelay(true);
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
                ",\"rssi\":" + String((int)wlanSignal) +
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

// Prueft das Passwort aus dem Formular (Feld "pw"). Wie am Tastenfeld: Nach
// PW_MAX_FEHLVERSUCHE falschen Passwoertern ist alles, was ein Passwort
// braucht, PW_SPERRE_MS lang gesperrt - sonst liesse es sich aus dem WLAN
// heraus beliebig schnell durchprobieren. Bei false ist die Antwort an den
// Browser schon gesendet.
bool passwortPruefen() {
  if (pwGesperrt && millis() - pwGesperrtSeit < PW_SPERRE_MS) {
    server.send(429, "text/plain", "Zu viele Fehlversuche - bitte spaeter erneut");
    return false;
  }
  pwGesperrt = false;

  if (server.arg("pw") != DASHBOARD_PW) {
    ereignisMerken("Falsches Dashboard-Passwort");
    if (++pwFehlversuche >= PW_MAX_FEHLVERSUCHE) {
      pwGesperrt     = true;
      pwGesperrtSeit = millis();
      pwFehlversuche = 0;
      char text[48];
      snprintf(text, sizeof(text), "Dashboard-Passwort %lu s gesperrt", PW_SPERRE_MS / 1000);
      ereignisMerken(text);
    }
    server.send(403, "text/plain", "Passwort falsch");
    return false;
  }
  pwFehlversuche = 0;
  return true;
}

// Das Passwort kommt per POST, damit es nicht in der Adresszeile und im
// Browserverlauf landet.
void handleFreigeben() {
  if (!passwortPruefen()) return;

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

// ---------- Anlage einstellen ----------
// PIN und Zeiten liegen im Hauptknoten. Das Dashboard schickt sie ueber die
// serielle Verbindung hin und wartet kurz auf die Antwort - der Webserver
// bearbeitet ohnehin eine Anfrage nach der anderen.
const unsigned long ANTWORT_WARTEN_MS = 1500;

bool pinGueltig(const char *p) {
  uint8_t n = 0;
  while (n < 9 && p[n]) {
    char c = p[n];
    if (!((c >= '0' && c <= '9') || (c >= 'A' && c <= 'D'))) return false;
    n++;
  }
  return n >= 4 && n <= 8;
}

// GET: geltende Zeiten und welche Push-Dienste eingerichtet sind
void handleEinstellungen() {
  if (!anlageZeitenBekannt && hauptknotenVerbunden()) hauptLink.println("EINST?");
  String json = String("{\"bekannt\":") + (anlageZeitenBekannt ? "true" : "false") +
                ",\"mind\":" + String(anlageFreigabeS) +
                ",\"hoechst\":" + String(anlageFreigabeMaxS) +
                ",\"alarm\":" + String(anlageAlarmS) +
                ",\"ntfy\":" + (pushAktiv() ? "true" : "false") +
                ",\"standardPw\":" + (strcmp(DASHBOARD_PW, "geheim") == 0 ? "true" : "false") + "}";
  server.send(200, "application/json", json);
}

// POST: Freigabe-Mindest-/Hoechstdauer und Alarmdauer in Sekunden
void handleZeiten() {
  if (!passwortPruefen()) return;
  if (!hauptknotenVerbunden()) {
    server.send(503, "text/plain", "Keine Verbindung zur Anlage");
    return;
  }

  // Grob begrenzen, damit der Befehl kurz bleibt - die echten Grenzen setzt der Hauptknoten
  long werte[3] = { server.arg("mind").toInt(), server.arg("hoechst").toInt(), server.arg("alarm").toInt() };
  for (uint8_t i = 0; i < 3; i++) {
    if (werte[i] < 0)    werte[i] = 0;
    if (werte[i] > 9999) werte[i] = 9999;
  }
  char befehl[40];
  snprintf(befehl, sizeof(befehl), "ZEITEN:%ld,%ld,%ld", werte[0], werte[1], werte[2]);
  uint8_t standVorher = anlageZeitenStand;
  hauptLink.println(befehl);

  unsigned long start = millis();
  while (anlageZeitenStand == standVorher && millis() - start < ANTWORT_WARTEN_MS) {
    linkBedienen();
    delay(5);
  }
  if (anlageZeitenStand == standVorher) {
    server.send(504, "text/plain", "Keine Antwort vom Hauptknoten");
    return;
  }

  // Der Hauptknoten haelt die Werte in Grenzen - zurueck kommen die, die gelten
  char text[80];
  snprintf(text, sizeof(text), "Gespeichert: Freigabe %u bis %u s, Alarm %u s",
           anlageFreigabeS, anlageFreigabeMaxS, anlageAlarmS);
  ereignisMerken("Freigabe- und Alarmzeiten geändert");
  server.send(200, "text/plain", text);
}

// POST: neue PIN fuers Tastenfeld
void handlePin() {
  if (!passwortPruefen()) return;
  if (!hauptknotenVerbunden()) {
    server.send(503, "text/plain", "Keine Verbindung zur Anlage");
    return;
  }

  String neu = server.arg("pin");
  neu.toUpperCase();
  if (!pinGueltig(neu.c_str())) {
    server.send(400, "text/plain", "PIN: 4 bis 8 Zeichen, nur 0-9 und A-D");
    return;
  }

  pinAntwort = 0;
  hauptLink.print("PIN:");
  hauptLink.println(neu);

  unsigned long start = millis();
  while (pinAntwort == 0 && millis() - start < ANTWORT_WARTEN_MS) {
    linkBedienen();
    delay(5);
  }
  if (pinAntwort == 1) {
    ereignisMerken("PIN am Tastenfeld geändert");
    server.send(200, "text/plain", "PIN geändert - gilt ab sofort");
  } else if (pinAntwort == -1) {
    server.send(400, "text/plain", "Der Hauptknoten hat die PIN abgelehnt");
  } else {
    server.send(504, "text/plain", "Keine Antwort vom Hauptknoten");
  }
}

// POST: Test-Push ueber ntfy
void handlePushTest() {
  if (!passwortPruefen()) return;
  if (!pushAktiv()) {
    server.send(400, "text/plain", "ntfy ist nicht eingerichtet - NTFY_THEMA in zugangsdaten.h eintragen");
    return;
  }
  pushAusloesen(PUSH_TEST);
  server.send(200, "text/plain", "Test-Push wird gesendet - das Ergebnis steht gleich unter Ereignisse");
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
  kameraSperre = xSemaphoreCreateMutex();

  // Nach einem Absturz mit Standardbild starten. Hat eine Kamera-Einstellung
  // den Absturz ausgeloest, wiederholt er sich sonst bei jedem Start.
  einstellungenLaden();
  const char *grund = absturzGrund();
  if (grund) {
    Serial.printf("Letzter Neustart durch %s - Kamera auf Standard\n", grund);
    kameraStandard();
    einstellungenSpeichern();
  }
  if (!kameraStarten()) {
    Serial.println("Kamera laesst sich nicht starten - Neustart in 5 s");
    delay(5000);
    ESP.restart();
  }

  WiFi.onEvent(wlanGetrennt, ARDUINO_EVENT_WIFI_STA_DISCONNECTED);
  WiFi.mode(WIFI_STA);
  if (!wlanVerbinden()) {
    Serial.println("Noch kein WLAN - Dashboard vorerst nicht erreichbar, Klingel geht trotzdem");
  }

  server.on("/", handleRoot);
  server.on("/capture", handleCapture);
  server.on("/status", handleStatus);
  server.on("/freigeben", HTTP_POST, handleFreigeben);
  server.on("/kamera", handleKamera);
  server.on("/einstellungen", HTTP_GET, handleEinstellungen);
  server.on("/zeiten", HTTP_POST, handleZeiten);
  server.on("/pin", HTTP_POST, handlePin);
  server.on("/pushtest", HTTP_POST, handlePushTest);
  server.begin();
  streamStarten();
  Serial.println("Webserver laeuft");

  if (pushAktiv()) {
    pushWarteschlange = xQueueCreate(5, sizeof(uint8_t));
    pushErgebnisse    = xQueueCreate(5, sizeof(PushErgebnis));
    xTaskCreate(pushAufgabe, "push", 16384, NULL, 1, NULL);
    Serial.printf("Push aktiv: ntfy, Thema %s\n", NTFY_THEMA);
  }

  if (grund) {
    char text[48];
    snprintf(text, sizeof(text), "Neustart (%s), Kamera auf Standard", grund);
    ereignisMerken(text);
  } else {
    ereignisMerken("Kameraknoten gestartet");
  }
  wlanBedienen();   // feste IP, Uhrzeit, Adresse anzeigen - sobald das WLAN steht
}

// ---------- Loop ----------
void loop() {
  server.handleClient();
  linkBedienen();
  wlanBedienen();
  verbindungUeberwachen();
  klingelBedienen();
  pushErgebnisseAuswerten();
  kameraUeberwachen();
}
