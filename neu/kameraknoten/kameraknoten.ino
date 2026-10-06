/*
  Alarmanlage - Kameraknoten
  ESP32-CAM (AI-Thinker) mit Webdashboard, Klingelknopf und Kamerabild.

  Aufgaben:
    - Kamerabild im Browser anzeigen
    - Klingelknopf: meldet sich im Dashboard
    - Freischalten aus der Ferne ueber das Dashboard

  Der ESP32-CAM ist NICHT fuer den Alarm zustaendig. Die Alarmlogik liegt
  komplett im ESP8266, damit die Anlage auch ohne Router und Internet
  weiterlaeuft. Dieses Board ist reiner Komfort.

  Verbindung zum ESP8266 (zwei Draehte plus GND):
    ESP32-CAM GPIO14 (TX) --> ESP8266 D3 (GPIO0, RX)
    ESP32-CAM GPIO13 (RX) <-- ESP8266 D4 (GPIO2, TX)
    GND beider Boards verbinden

  Protokoll (Textzeilen, 9600 Baud):
    CAM -> ESP8266 : FREI        Freigabe aus dem Dashboard
                     KLINGEL     Klingelknopf wurde gedrueckt
                     IP:x.x.x.x  Adresse des Dashboards, alle 10 s
    ESP8266 -> CAM : Z:0/1/2     Zustand SCHARF/FREI/ALARM

  Board in der IDE: "AI Thinker ESP32-CAM"
  Partition Scheme: "Huge APP (3MB No OTA/1MB SPIFFS)"

  Nicht zu verwechseln mit dem Espressif-Beispiel "CameraWebServer": Das
  zeigt nur das Kamerabild und spricht nicht mit dem Hauptknoten.
*/

#include "esp_camera.h"
#include <WiFi.h>
#include <WebServer.h>
#include <ESPmDNS.h>

// ---------- Anpassen ----------
const char* WLAN_SSID     = "DEIN_WLAN";
const char* WLAN_PASSWORT = "DEIN_WLAN_PASSWORT";
const char* DASHBOARD_PW  = "geheim";       // Passwort fuers Freischalten - lang waehlen, nicht "geheim" lassen
const char* MDNS_NAME     = "alarmanlage";  // Dashboard auch unter http://alarmanlage.local
const unsigned long KLINGEL_ANZEIGE_MS = 60000;  // Klingeln 60 s im Dashboard zeigen
const uint8_t       PW_MAX_FEHLVERSUCHE = 5;     // falsche Passwoerter bis zur Sperre
const unsigned long PW_SPERRE_MS       = 60000;  // Sperre fuers Freischalten nach zu vielen Fehlversuchen

// Feste Adresse fuers Dashboard. Muss im Netz deines WLANs liegen und darf
// von keinem anderen Geraet benutzt werden. Router, Netzmaske und DNS holt
// sich der Sketch selbst. Passt die Adresse nicht zum WLAN, bleibt es bei der
// automatisch vergebenen - die steht dann im Monitor.
const bool      FESTE_IP_NUTZEN = true;
const IPAddress FESTE_IP(192, 168, 178, 250);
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

WebServer server(80);
HardwareSerial hauptLink(1);   // nicht "link" nennen - so heisst schon eine Systemfunktion

uint8_t anlagenZustand = 0;          // 0 SCHARF, 1 FREI, 2 ALARM
bool    zustandBekannt = false;      // schon eine gueltige Meldung vom ESP8266 bekommen
unsigned long letzteZustandsMeldung = 0;
unsigned long klingelZeit = 0;
bool klingelAktiv = false;
String linkPuffer = "";

uint8_t       pwFehlversuche = 0;
bool          pwGesperrt     = false;
unsigned long pwGesperrtSeit = 0;

// ---------- Kamera ----------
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

  if (psramFound()) {
    config.frame_size   = FRAMESIZE_VGA;   // 640x480
    config.jpeg_quality = 12;
    config.fb_count     = 2;
    config.fb_location  = CAMERA_FB_IN_PSRAM;
    config.grab_mode    = CAMERA_GRAB_LATEST;      // immer das neueste Bild, kein altes aus dem Puffer
  } else {
    config.frame_size   = FRAMESIZE_QVGA;  // 320x240
    config.jpeg_quality = 15;
    config.fb_count     = 1;
    config.fb_location  = CAMERA_FB_IN_DRAM;
    config.grab_mode    = CAMERA_GRAB_WHEN_EMPTY;
  }

  esp_err_t err = esp_camera_init(&config);
  if (err != ESP_OK) {
    Serial.printf("Kamera-Fehler 0x%x\n", err);
    return false;
  }
  return true;
}

// ---------- Verbindung zum ESP8266 ----------
// Der Hauptknoten meldet seinen Zustand alle 2 s. Bleibt das aus, ist er
// aus, abgesteckt oder die Leitung ist unterbrochen - dann darf das
// Dashboard keinen alten Zustand mehr anzeigen.
bool hauptknotenVerbunden() {
  return zustandBekannt && millis() - letzteZustandsMeldung < LINK_TIMEOUT_MS;
}

void freigabeSenden() {
  hauptLink.println("FREI");
  Serial.println("Freigabe an ESP8266 gesendet");
}

void linkBedienen() {
  while (hauptLink.available()) {
    char c = hauptLink.read();
    if (c == '\n') {
      linkPuffer.trim();
      // Nur "Z:0" bis "Z:2" annehmen. Stoerungen auf der Leitung ergaben
      // mit toInt() sonst 0 = "Scharf" und galten als Lebenszeichen.
      if (linkPuffer.length() == 3 && linkPuffer.startsWith("Z:") &&
          linkPuffer[2] >= '0' && linkPuffer[2] <= '2') {
        anlagenZustand        = linkPuffer[2] - '0';
        zustandBekannt        = true;
        letzteZustandsMeldung = millis();
        Serial.printf("Zustand vom ESP8266: %d\n", anlagenZustand);
      }
      linkPuffer = "";
    } else if (c != '\r' && linkPuffer.length() < 32) {
      linkPuffer += c;
    }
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
  static bool          festeIpVersucht = false;
  static bool          mdnsLaeuft      = false;
  static unsigned long letzteIpMeldung = 0;

  bool jetztVerbunden = (WiFi.status() == WL_CONNECTED);

  // Feste IP beim ersten Verbinden uebernehmen. Frueher geschah das nur in
  // setup() - kam das WLAN spaeter als nach 20 s, blieb es dauerhaft bei der
  // automatisch vergebenen Adresse.
  if (jetztVerbunden && FESTE_IP_NUTZEN && !festeIpVersucht) {
    festeIpVersucht = true;
    festeIpUebernehmen();
    jetztVerbunden = (WiFi.status() == WL_CONNECTED);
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

// ---------- Webseiten ----------
const char SEITE[] PROGMEM = R"HTML(
<!DOCTYPE html><html lang="de"><head>
<meta charset="utf-8"><meta name="viewport" content="width=device-width,initial-scale=1">
<title>Alarmanlage</title>
<style>
body{font-family:system-ui,sans-serif;margin:0;padding:16px;background:#1c1c1e;color:#eee}
h1{font-size:20px;font-weight:500;margin:0 0 16px}
img{width:100%;max-width:640px;border-radius:12px;background:#000;display:block}
.karte{background:#2c2c2e;border-radius:12px;padding:16px;margin:16px 0;max-width:640px}
.zeile{display:flex;justify-content:space-between;align-items:center;margin-bottom:12px}
.status{font-weight:500;padding:4px 12px;border-radius:999px;font-size:14px}
.scharf{background:#2d4a2d;color:#9fe1a0}
.frei{background:#4a4522;color:#f0d97b}
.alarm{background:#4a2626;color:#ff9a9a}
.weg{background:#3a3a3c;color:#aeaeb2}
.klingel{background:#1e3a5f;color:#8fc4ff;padding:12px;border-radius:8px;margin-bottom:12px}
input,button{font-size:16px;padding:10px;border-radius:8px;border:1px solid #48484a;
 background:#3a3a3c;color:#eee;box-sizing:border-box}
button{background:#0a84ff;border:none;font-weight:500;cursor:pointer;width:100%;margin-top:8px}
button:active{background:#0060df}
.hinweis{color:#8e8e93;font-size:13px;margin-top:8px}
</style></head><body>
<h1>Alarmanlage</h1>
<img id="bild" alt="Kamerabild">
<div class="karte">
  <div id="klingelbox"></div>
  <div class="zeile"><span>Zustand</span><span id="status" class="status">...</span></div>
  <input id="pw" type="password" placeholder="Passwort" autocomplete="current-password">
  <button onclick="frei()">Freischalten</button>
  <div class="hinweis" id="meldung"></div>
</div>
<script>
// Naechstes Bild erst anfordern, wenn das vorige da ist. Mit festem Takt
// stauten sich bei langsamem WLAN die Anfragen, und /status kam nicht durch.
const bild=document.getElementById('bild');
function bildNeu(){bild.src='/capture?t='+Date.now();}
bild.onload=()=>setTimeout(bildNeu,300);
bild.onerror=()=>setTimeout(bildNeu,2000);
bildNeu();
function zeige(text,klasse){
  const s=document.getElementById('status');
  s.textContent=text;s.className='status '+klasse;
}
function status(){
  fetch('/status').then(r=>r.json()).then(d=>{
    const namen=['Scharf','Freigegeben','ALARM'];
    const klassen=['scharf','frei','alarm'];
    if(d.verbunden) zeige(namen[d.zustand]||'?',klassen[d.zustand]||'');
    else zeige('Keine Verbindung zur Anlage','weg');
    document.getElementById('klingelbox').innerHTML=
      d.klingel?'<div class="klingel">Es hat geklingelt</div>':'';
  }).catch(()=>zeige('Dashboard nicht erreichbar','weg'));
}
setInterval(status,1500);status();
function frei(){
  const pw=document.getElementById('pw').value;
  const m=document.getElementById('meldung');
  fetch('/freigeben',{method:'POST',
    headers:{'Content-Type':'application/x-www-form-urlencoded'},
    body:'pw='+encodeURIComponent(pw)})
  .then(r=>r.text()).then(t=>{m.textContent=t;status();})
  .catch(()=>{m.textContent='Dashboard nicht erreichbar';});
}
</script></body></html>
)HTML";

void handleRoot() {
  server.send_P(200, "text/html", SEITE);
}

void handleCapture() {
  camera_fb_t *fb = esp_camera_fb_get();
  if (!fb) {
    server.send(500, "text/plain", "Kein Bild");
    return;
  }
  server.setContentLength(fb->len);
  server.send(200, "image/jpeg", "");
  server.sendContent((const char *)fb->buf, fb->len);
  esp_camera_fb_return(fb);
}

void handleStatus() {
  String json = "{\"zustand\":" + String(anlagenZustand) +
                ",\"verbunden\":" + (hauptknotenVerbunden() ? "true" : "false") +
                ",\"klingel\":" + (klingelAktiv ? "true" : "false") + "}";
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
    if (++pwFehlversuche >= PW_MAX_FEHLVERSUCHE) {
      pwGesperrt     = true;
      pwGesperrtSeit = millis();
      pwFehlversuche = 0;
      Serial.println("Dashboard: zu viele falsche Passwoerter - Freischalten gesperrt");
    }
    server.send(403, "text/plain", "Passwort falsch");
    return;
  }
  pwFehlversuche = 0;
  freigabeSenden();
  klingelAktiv = false;
  if (hauptknotenVerbunden()) {
    server.send(200, "text/plain", "Freigabe gesendet");
  } else {
    server.send(503, "text/plain", "Freigabe gesendet - aber keine Verbindung zur Anlage");
  }
}

// ---------- Setup ----------
void setup() {
  Serial.begin(115200);
  delay(300);
  Serial.println("\nKameraknoten startet");

  pinMode(PIN_KLINGEL, INPUT_PULLUP);
  hauptLink.begin(9600, SERIAL_8N1, PIN_LINK_RX, PIN_LINK_TX);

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
  server.begin();
  Serial.println("Webserver laeuft");

  wlanBedienen();   // feste IP und Adresse anzeigen, sobald das WLAN steht
}

// ---------- Loop ----------
void loop() {
  server.handleClient();
  linkBedienen();
  wlanBedienen();

  // Klingelknopf, entprellt: zaehlt erst, wenn er 30 ms stabil gedrueckt ist,
  // und klingelt pro Druck nur einmal. Frueher klingelte es jede Sekunde neu,
  // solange jemand den Knopf festhielt.
  static bool          rohVorher     = false;
  static unsigned long rohSeit       = 0;
  static bool          gedrueckt     = false;
  static unsigned long letzteKlingel = 0;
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
      Serial.println("Es hat geklingelt");
    }
  }

  if (klingelAktiv && millis() - klingelZeit > KLINGEL_ANZEIGE_MS) {
    klingelAktiv = false;
  }
}
