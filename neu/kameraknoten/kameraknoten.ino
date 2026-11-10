/* ===========================================================================
   ALARMANLAGE - KAMERAKNOTEN
   Lernfeld 7, Cyber-Physische Systeme
   ---------------------------------------------------------------------------
   Board:            AI Thinker ESP32-CAM
   Partition Scheme: Huge APP (3MB No OTA/1MB SPIFFS)
   PSRAM:            Enabled
   Bibliotheken:     alle im Boardpaket "esp32 by Espressif Systems"
                     enthalten, keine zusaetzliche Installation noetig
   Dateien:          kameraknoten.ino  - dieses Programm
                     stream.cpp        - Livebild auf Port 81
                     zugangsdaten.h    - WLAN, Passwort, Push-Thema
                     (alle drei im selben Ordner "kameraknoten")
   ---------------------------------------------------------------------------

   AUFGABE DES KNOTENS

   Der Kameraknoten ist die Mensch-Maschine-Schnittstelle der Anlage:

       SENSORIK          VERARBEITUNG             AKTORIK / AUSGABE
       ---------------   ----------------------   --------------------------
       OV2640-Kamera     ESP32 (zwei Kerne)       Webdashboard im Browser
       Klingelknopf      zwei Webserver           Befehle an den Hauptknoten
                         FreeRTOS-Tasks           Push-Meldung aufs Handy
                         WLAN-Stack               Blitz-LED

   Bewusste Entwurfsentscheidung: Dieser Knoten enthaelt KEINE Alarmlogik.
   Er zeigt an, meldet und gibt Befehle weiter, mehr nicht. Faellt er aus,
   ueberwacht und alarmiert die Anlage unveraendert weiter - nur Bild,
   Fernfreigabe und Meldungen fehlen dann. Die sicherheitsrelevante
   Funktion haengt damit nicht an der unzuverlaessigsten Komponente der
   Kette, dem WLAN.

   Funktionen:
     - Livebild im Browser (MJPEG) oder laufend Einzelbilder, umschaltbar
     - Bild geht beim Klingeln und bei Alarm von selbst an
     - Freischalten bzw. Alarm ausschalten aus der Ferne, mit Passwort
     - Anlage einstellen: PIN am Tastenfeld, Freigabe- und Alarmdauer
     - Kamera einstellen: Aufloesung, Kompression, Helligkeit, Kontrast,
       Saettigung, Belichtung, Lichtsituation, Blitz-LED, Drehen
     - Ereignisliste mit Uhrzeit (Klingel, Alarm, Freigabe, Verbindung)
     - Push-Meldungen mit Foto ueber ntfy
     - Selbstueberwachung: Kamera-Waechter, WLAN-Wiederverbindung,
       Neustartgrund in der Ereignisliste

   ---------------------------------------------------------------------------
   WARUM EIN ZWEITES BOARD

   Der ESP8266 des Hauptknotens kann keine Kamera betreiben: Ihm fehlen die
   parallele Kameraschnittstelle und der Arbeitsspeicher fuer Bildpuffer.
   Ein einzelnes VGA-Bild belegt als JPEG schon mehrere zehn Kilobyte, der
   ESP8266 hat insgesamt rund 40 kB freien Heap. Der ESP32-CAM bringt
   dagegen eine eigene Kameraschnittstelle, zwei Prozessorkerne und 4 MB
   PSRAM (externer Zusatzspeicher) mit.

   ---------------------------------------------------------------------------
   VERKABELUNG

       Signal                       ESP32-CAM   verbunden mit
       ---------------------------  ----------  --------------------------
       Link RX                      GPIO13      ESP8266 D4 (TX)
       Link TX                      GPIO14      ESP8266 D3 (RX)
       Klingelknopf gegen GND       GPIO15      (interner Pull-up aktiv)
       Blitz-LED (auf der Platine)  GPIO4      -
       Masse                        GND         GND des ESP8266 - an der
                                                Kamera NUR den GND neben 5V
       Versorgung                   5V / GND    Netzteil, mindestens 1 A

   Sende- und Empfangsleitung sind gekreuzt: Was der eine sendet, empfaengt
   der andere. Die gemeinsame Masse ist zwingend, sonst fehlt den Pegeln der
   Bezugspunkt, und die Uebertragung funktioniert nicht, obwohl beide
   Boards fuer sich laufen.

   ---------------------------------------------------------------------------
   PROTOKOLL ZUM HAUPTKNOTEN (9600 Baud, 8N1, eine Nachricht je Zeile)

       Richtung         Nachricht              Bedeutung
       ---------------  ---------------------  ------------------------------
       CAM -> ESP8266   FREI                   Freigabe aus dem Dashboard
                        KLINGEL                Klingelknopf gedrueckt
                        IP:x.x.x.x             Adresse des Dashboards, alle 10 s
                        EINST?                 bitte Zeiten melden
                        ZEITEN:min,max,alarm   neue Zeiten in Sekunden
                        PIN:xxxx               neue PIN fuers Tastenfeld
       ESP8266 -> CAM   Z:0 / Z:1 / Z:2        Zustand SCHARF/FREI/ALARM, alle 2 s
                        E:min,max,alarm        geltende Zeiten
                        PIN:OK / PIN:FEHLER    Antwort auf PIN:xxxx

   Die PIN kennt nur der Hauptknoten. Das Dashboard kann sie setzen, aber
   nicht auslesen.

   ---------------------------------------------------------------------------
   PUSH-MELDUNGEN UEBER NTFY

   Bei Klingel und Alarm bekommt das Handy eine Meldung mit Foto, faellt der
   Hauptknoten aus, eine Warnung als Text. Uebertragen wird ueber ntfy, einen
   freien Benachrichtigungsdienst nach dem Prinzip Veroeffentlichen und
   Abonnieren (publish/subscribe):

       Kameraknoten  --HTTPS PUT/POST-->  ntfy.sh/<Thema>  -->  ntfy-App
       (Herausgeber)                      (Vermittler)          (Abonnent)

   Herausgeber und Abonnent kennen sich nicht, sie vereinbaren nur den
   Namen des Themas. Es braucht kein Konto und keinen Schluessel - der
   Themenname ist das einzige Geheimnis. Wer ihn kennt, liest mit.

   Auf dem Handy: App "ntfy" installieren, auf "+" tippen, den Wert von
   NTFY_THEMA aus zugangsdaten.h eintragen, Server ntfy.sh lassen,
   abonnieren. Fertig.

   ---------------------------------------------------------------------------
   HINWEIS VOR DER ABGABE
   In zugangsdaten.h stehen WLAN-Zugangsdaten, das Dashboard-Passwort und
   das ntfy-Thema im Klartext. Vor einer Abgabe oder Veroeffentlichung
   durch Platzhalter ersetzen. Deshalb liegen sie in einer eigenen Datei:
   Alle Geheimnisse stehen an genau einer Stelle.
   =========================================================================== */

#include "esp_camera.h"
#include <WiFi.h>
#include <WiFiClientSecure.h>
#include <HTTPClient.h>
#include <WebServer.h>
#include <ESPmDNS.h>
#include <Preferences.h>
#include <time.h>
#include <esp_system.h>

// WLAN_SSID, WLAN_PASSWORT, DASHBOARD_PW und NTFY_THEMA
#include "zugangsdaten.h"

/* ---------------------------------------------------------------------------
   KONFIGURATION
   --------------------------------------------------------------------------- */

const char* MDNS_NAME = "alarmanlage";   // Dashboard auch unter http://alarmanlage.local

const unsigned long KLINGEL_ANZEIGE_MS  = 60000;  // Klingeln so lange im Dashboard zeigen
const uint8_t       PW_MAX_FEHLVERSUCHE = 5;      // falsche Passwoerter bis zur Sperre
const unsigned long PW_SPERRE_MS        = 60000;  // Sperre nach zu vielen Fehlversuchen

/* Feste Adresse fuers Dashboard. Muss im Netz des WLANs liegen und darf von
   keinem anderen Geraet benutzt werden. Router, Netzmaske und DNS holt sich
   der Sketch selbst aus der automatischen Vergabe (DHCP). Passt die Adresse
   nicht zum WLAN oder ist sie belegt, bleibt es bei der automatisch
   vergebenen - die steht im seriellen Monitor.                              */
const bool      FESTE_IP_NUTZEN = true;
const IPAddress FESTE_IP(192, 168, 178, 250);

/* WLAN-Sendeleistung. Ab Werk sendet der ESP32 mit WIFI_POWER_19_5dBm.
   Weitere Stufen: WIFI_POWER_17dBm, _15dBm, _13dBm, _11dBm, _8_5dBm.
   Zur Einordnung: dBm ist eine logarithmische Leistungsangabe bezogen auf
   1 mW. 19,5 dBm sind rund 90 mW, 13 dBm nur 20 mW - ein Viertel davon.

   Das Livebild ist fast reiner Sendebetrieb: Die Kamera schickt, der
   Browser empfaengt. Mit weniger Sendeleistung kommt beim Router ein
   schwaecheres Signal an, er handelt eine niedrigere Datenrate aus, und
   Pakete muessen oefter wiederholt werden - das Bild ruckelt oder laedt
   gar nicht. Deshalb steht hier wieder die volle Leistung.
   Kehrseite: hoehere Stromspitzen beim Senden. Steht unter "Ereignisse"
   "Neustart (Unterspannung)", zuerst die Stromversorgung verbessern
   (Netzteil, kurzes Kabel, Elko - siehe Projektdokumentation, Abschnitt 4)
   und erst dann hier eine Stufe niedriger gehen.                           */
const wifi_power_t WLAN_SENDELEISTUNG = WIFI_POWER_19_5dBm;

/* Push-Meldungen. Das Thema (NTFY_THEMA) steht in zugangsdaten.h, leer =
   keine Meldungen.                                                         */
const char* NTFY_SERVER = "https://ntfy.sh";
const unsigned long PUSH_KLINGEL_PAUSE_MS = 15000;   // hoechstens eine Klingelmeldung je 15 s

// Zeitzone fuer die Uhrzeit (POSIX-Format: Mitteleuropa, mit Sommerzeit)
const char* ZEITZONE = "CET-1CEST,M3.5.0,M10.5.0/3";

/* Takt fuer die Kamera (XCLK). Bei Bildstreifen oder Aussetzern auf
   16000000 verringern - manche Nachbauten der Platine sind bei 20 MHz
   grenzwertig.                                                             */
const int XCLK_HZ = 20000000;

/* Blitz-LED. Die weisse LED zieht bei voller Helligkeit ueber 100 mA aus
   der 5-V-Versorgung. Zusammen mit den Stromspitzen des WLAN-Senders kann
   das die Spannung so weit einbrechen lassen, dass der ESP32 neu startet.
   Deshalb ist die Helligkeit im Dashboard begrenzt. Mit kraeftigem
   Netzteil darf der Wert auf 100.                                          */
const uint8_t LICHT_MAX_PROZENT = 60;

const unsigned long WLAN_NEUSTART_MS = 300000;   // so lange ganz ohne WLAN, dann Neustart (5 min)

/* ---------------------------------------------------------------------------
   INTERNE ZEITEN
   --------------------------------------------------------------------------- */

const unsigned long IP_MELDEN_MS      = 10000;  // IP regelmaessig melden, falls der ESP8266 spaeter startet
const unsigned long LINK_TIMEOUT_MS   = 6000;   // so lange keine Zustandsmeldung (kommt alle 2 s) = Hauptknoten weg
const unsigned long KAMERA_HAENGT_MS  = 15000;  // so lange auf ein Bild warten = Kamera haengt
const uint8_t       KAMERA_MAX_FEHLER = 3;      // so viele Bildabrufe in Folge ohne Bild = Kamera haengt
const unsigned long WLAN_NEU_MS       = 15000;  // ohne WLAN: so oft selbst einen Verbindungsversuch starten
const unsigned long ANTWORT_WARTEN_MS = 1500;   // so lange auf eine Antwort des Hauptknotens warten
const unsigned long DIAGNOSE_MS       = 30000;  // Diagnosezeile im seriellen Monitor

/* ---------------------------------------------------------------------------
   PINBELEGUNG
   --------------------------------------------------------------------------- */

const int PIN_KLINGEL = 15;   // Taster gegen GND, interner Pull-up aktiv
const int PIN_LINK_TX = 14;   // zum ESP8266 D3
const int PIN_LINK_RX = 13;   // vom ESP8266 D4
const int PIN_BLITZ   = 4;    // weisse Leistungs-LED auf der Platine

/* PWM-Kanal fuer die Blitz-LED. Die Kamera belegt fuer ihren Takt XCLK
   bereits Kanal 0 und Timer 0 der LEDC-Einheit (LED Control, die PWM-
   Hardware des ESP32). Kanal 7 laeuft auf Timer 3 und kommt der Kamera
   damit sicher nicht in die Quere.                                         */
const uint8_t BLITZ_KANAL = 7;

/* Kameraanschluss des AI-Thinker-Moduls. Die Kamera liefert ihre Bilddaten
   parallel ueber acht Datenleitungen Y2 bis Y9 zuzueglich der Taktsignale
   PCLK (Pixeltakt), VSYNC (neues Bild) und HREF (neue Zeile). Konfiguriert
   wird sie ueber einen eigenen I2C-aehnlichen Bus (SCCB) an SIOD und SIOC.
   Diese Pins sind durch das Platinenlayout fest vorgegeben.                */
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

// in stream.cpp
void streamStarten();
extern volatile uint16_t streamBilderMal10;   // gemessene Bildrate in Zehntelbildern je Sekunde
extern volatile uint32_t streamKennung;       // Kennung des laufenden Streams, 0 = keiner
extern volatile uint32_t streamLetztesBild;   // millis() beim letzten gesendeten Bild

/* ---------------------------------------------------------------------------
   GLOBALE DATEN

   Alle eigenen Typen stehen vor der ersten Funktion: Die Arduino-IDE setzt
   die automatisch erzeugten Funktionsprototypen dorthin, und dort muessen
   die Typen schon bekannt sein.

   Nebenlaeufigkeit: Auf dem ESP32 laufen mehrere FreeRTOS-Tasks parallel,
   teils auf verschiedenen Kernen - loop(), der Stream-Server, der Push-Task
   und der WLAN-Task. Variablen, die mehrere davon benutzen, sind volatile:
   Das verhindert, dass der Compiler Zugriffe wegoptimiert oder in
   Registern zwischenspeichert, sonst saehe ein Task die Aenderung des
   anderen womoeglich nie. Die Werte sind hoechstens 32 Bit gross und werden
   in einem Maschinenbefehl geschrieben, ein halb geschriebener Wert kann
   also nicht gelesen werden. Fuer die Kamera selbst reicht das nicht - dort
   sorgt ein Mutex fuer geordneten Zugriff (siehe kameraSperre).
   --------------------------------------------------------------------------- */

WebServer      server(80);
HardwareSerial hauptLink(1);   // UART1; nicht "link" nennen - so heisst schon eine Systemfunktion
Preferences    einstellungen;  // Schluessel-Wert-Speicher im Flash (NVS)

/* Stream, Einzelbild und Push holen ihre Bilder aus verschiedenen Tasks,
   das Dashboard stellt die Kamera aus loop() um. Ein Mutex (gegenseitiger
   Ausschluss) laesst immer nur einen davon an die Kamera - sonst koennte
   die Aufloesung mitten in einer Aufnahme umgestellt werden, und der
   Kameratreiber stuerzt ab. Siehe bildHolen() und kameraEinstellen().      */
SemaphoreHandle_t kameraSperre = NULL;

// Kamera-Waechter: bildHolen() zaehlt Abrufe ohne Bild in Folge und merkt
// sich, seit wann es auf ein Bild wartet - siehe kameraUeberwachen().
volatile uint8_t       kameraFehler   = 0;
volatile unsigned long bildWartetSeit = 0;   // 0 = wartet gerade nicht
bool                   hatPsram       = false;

/* Ueberlebt ESP.restart(): RTC_NOINIT_ATTR legt die Variable in den RTC-
   Speicher und nimmt sie von der Initialisierung beim Start aus. So weiss
   der Knoten nach einem selbst ausgeloesten Neustart, warum er neu
   gestartet ist. Nach "Strom an" steht hier Zufall - deshalb zaehlen nur
   genau diese Marken.                                                      */
RTC_NOINIT_ATTR uint32_t neustartMarke;
const uint32_t MARKE_KAMERA_HING = 0x4B414D48;   // "KAMH"
const uint32_t MARKE_WLAN_WEG    = 0x574C414E;   // "WLAN"

// WLAN: Grund der letzten Trennung. Setzt der WLAN-Task, ausgewertet wird er
// in wlanBedienen() - die Ereignisliste wird nur aus loop() beschrieben.
volatile uint8_t wlanTrennGrund = 0;
int8_t           wlanSignal     = 0;   // zuletzt gemessene Signalstaerke in dBm, 0 = unbekannt

// Zustand der Anlage, wie ihn der Hauptknoten meldet
uint8_t       anlagenZustand        = 0;      // 0 SCHARF, 1 FREI, 2 ALARM
bool          zustandBekannt        = false;  // schon eine gueltige Meldung bekommen
unsigned long letzteZustandsMeldung = 0;
char          linkPuffer[33];                 // festes Feld statt String, siehe Hauptknoten
uint8_t       linkLaenge            = 0;

// Zeiten der Anlage, wie sie der Hauptknoten meldet (E:...)
bool     anlageZeitenBekannt = false;
uint16_t anlageFreigabeS     = 0;
uint16_t anlageFreigabeMaxS  = 0;
uint16_t anlageAlarmS        = 0;
uint8_t  anlageZeitenStand   = 0;   // zaehlt bei jeder E:-Zeile hoch - so erkennt das Dashboard die Antwort
int8_t   pinAntwort          = 0;   // 1 = PIN:OK, -1 = PIN:FEHLER, 0 = noch keine

// Klingel
bool          klingelAktiv = false;
unsigned long klingelZeit  = 0;

// Sperre fuers Dashboard-Passwort
uint8_t       pwFehlversuche = 0;
bool          pwGesperrt     = false;
unsigned long pwGesperrtSeit = 0;

/* Aufloesungen zur Auswahl. Die Zahlenwerte kommen aus der Aufzaehlung der
   Kamerabibliothek und werden nicht fest eingetragen - verschiebt eine neue
   Version der Bibliothek die Nummerierung, bleibt die Zuordnung richtig.
   160 x 120 gibt es absichtlich nicht: Darauf ist niemand zu erkennen, und
   beim Umstellen darauf ist die Kamera abgestuerzt.                        */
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

/* JPEG-Qualitaetsstufe, 10 = sehr gut bis 63 = grob. Der Wert ist der
   Quantisierungsfaktor: Je hoeher, desto staerker werden die feinen
   Bildanteile (hohe Ortsfrequenzen) zusammengefasst, desto kleiner die
   Datei und desto hoeher die erreichbare Bildrate. Unter 10 reisst bei
   grossen Aufloesungen der Ausgabepuffer, ueber 40 wird das Bild klotzig.  */
const uint8_t QUALITAET_STANDARD = 12;
const uint8_t QUALITAET_MIN      = 10;
const uint8_t QUALITAET_MAX      = 40;

/* Kamera-Einstellungen, im Flash gespeichert. Helligkeit, Kontrast,
   Saettigung und Belichtung reichen beim OV2640 von -2 bis +2.
   Lichtsituation ist der Weissabgleich: 0 = automatisch, sonst eine feste
   Voreinstellung fuer die Farbtemperatur der Beleuchtung.                 */
uint8_t aufloesungMax  = AUFLOESUNG_ANZAHL - 1;   // ohne PSRAM weniger, siehe kameraStarten()
uint8_t aufloesung     = AUFLOESUNG_STANDARD;     // Stelle in AUFLOESUNGEN
uint8_t qualitaet      = QUALITAET_STANDARD;
bool    gedreht        = false;
int8_t  helligkeit     = 0;
int8_t  kontrast       = 0;
int8_t  saettigung     = 0;
int8_t  belichtung     = 0;
uint8_t lichtsituation = 0;   // 0 Auto, 1 Sonnig, 2 Bewoelkt, 3 Buero, 4 Zuhause
uint8_t licht          = 0;   // Blitz-LED in Prozent

// Ereignisliste fuers Dashboard. Ringpuffer: Der elfte Eintrag
// ueberschreibt den aeltesten, der Speicherbedarf bleibt fest.
struct Ereignis { unsigned long ms; time_t zeit; char text[64]; };
const uint8_t EREIGNIS_MAX = 10;
Ereignis ereignisse[EREIGNIS_MAX];
uint8_t  ereignisAnzahl  = 0;
uint8_t  ereignisSchreib = 0;   // hier kommt das naechste hin

/* Push-Meldungen laufen in einem eigenen Task: Eine verschluesselte
   Verbindung aufzubauen und ein Foto hochzuladen dauert ein paar Sekunden,
   und so lange sollen Klingel, Dashboard und Verbindung nicht stehen.
   loop() legt nur die Art der Meldung in eine Warteschlange (Queue) und
   kehrt sofort zurueck. Eine FreeRTOS-Queue ist von sich aus threadsicher. */
enum PushArt { PUSH_KLINGEL, PUSH_ALARM, PUSH_VERBINDUNG };
QueueHandle_t pushWarteschlange = NULL;

// Ergebnis einer Push-Meldung, vom Push-Task zurueck an loop().
// code: HTTP-Status von ntfy (200 = gesendet), 0 = kein WLAN, negativ = keine Verbindung.
struct PushErgebnis { uint8_t art; int code; };
QueueHandle_t pushErgebnisse = NULL;
int           letzterPushCode = 1;   // 1 = noch keine Meldung gesendet

bool pushOk(int code) { return code >= 200 && code < 300; }

/* ---------------------------------------------------------------------------
   HILFSFUNKTIONEN
   --------------------------------------------------------------------------- */

bool zeitBekannt() {
  return time(nullptr) > 1700000000;   // NTP hat geantwortet (Unix-Zeit nach Nov. 2023)
}

void uhrzeitText(time_t t, char *ziel, size_t laenge) {
  struct tm zeit;
  localtime_r(&t, &zeit);              // threadsichere Variante von localtime()
  strftime(ziel, laenge, "%H:%M", &zeit);
}

/* Prozentkodierung fuer eine URL. Buchstaben, Ziffern und - _ . ~ bleiben
   stehen, alles andere wird zu %XX. Umlaute bestehen in UTF-8 aus zwei
   Bytes und werden dadurch zu zwei solchen Gruppen, zum Beispiel das
   u-Umlaut zu %C3%BC.                                                      */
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

/* Laufzeitunabhaengiger Vergleich fuer das Dashboard-Passwort.
   strcmp() bricht beim ersten abweichenden Zeichen ab - die Antwortzeit
   verriete einem Angreifer im WLAN, wie viele Zeichen am Anfang schon
   stimmen (Seitenkanalangriff ueber die Laufzeit). Hier haengt die Laufzeit
   nur von der Laenge des Geheimnisses ab, nicht von der Eingabe.          */
bool gleich(const char *eingabe, const char *geheim) {
  size_t le = strlen(eingabe);
  size_t lg = strlen(geheim);
  uint8_t unterschied = (le != lg) ? 1 : 0;
  for (size_t i = 0; i < lg; i++) {
    char c = (i < le) ? eingabe[i] : 0;
    unterschied |= (uint8_t)(c ^ geheim[i]);
  }
  return unterschied == 0;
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

/* ---------------------------------------------------------------------------
   KAMERA
   --------------------------------------------------------------------------- */

/* Ein Bild von der Kamera, aus jedem Task heraus. Zurueckgeben mit
   esp_camera_fb_return(), sobald es verschickt ist - der Treiber hat nur
   zwei Bildpuffer, ein nicht zurueckgegebener Puffer legt die Kamera still.
   Zaehlt nebenbei fuer kameraUeberwachen() mit, ob die Kamera noch Bilder
   liefert.                                                                 */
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

/* Kamera-Waechter (Watchdog-Prinzip in Software). Haengt die Kamera, hilft
   nur ein Neustart des Kameraknotens. Die Alarmanlage selbst laeuft auf dem
   Hauptknoten ungestoert weiter. Nach dem Neustart steht "Kamera hing" in
   der Ereignisliste.                                                       */
void kameraUeberwachen() {
  unsigned long seit = bildWartetSeit;
  bool haengt = seit && millis() - seit > KAMERA_HAENGT_MS;
  if (!haengt && kameraFehler < KAMERA_MAX_FEHLER) return;

  Serial.println("Kamera liefert keine Bilder mehr - Neustart");
  neustartMarke = MARKE_KAMERA_HING;
  delay(100);
  ESP.restart();
}

/* Blitz-LED ueber Pulsweitenmodulation. Die Helligkeit ergibt sich aus dem
   Tastverhaeltnis: Bei 5 kHz und 8 Bit Aufloesung sind 256 Stufen
   einstellbar, fuer das Auge flimmerfrei. Ab Boardpaket 3.0 werden PWM-
   Kanaele ueber den Pin angesprochen, davor ueber die Kanalnummer.        */
void lichtStarten() {
#if ESP_ARDUINO_VERSION_MAJOR >= 3
  ledcAttachChannel(PIN_BLITZ, 5000, 8, BLITZ_KANAL);
#else
  ledcSetup(BLITZ_KANAL, 5000, 8);
  ledcAttachPin(PIN_BLITZ, BLITZ_KANAL);
#endif
}

void lichtSetzen() {
  uint32_t tastgrad = (uint32_t)licht * 255 / 100;
#if ESP_ARDUINO_VERSION_MAJOR >= 3
  ledcWrite(PIN_BLITZ, tastgrad);
#else
  ledcWrite(BLITZ_KANAL, tastgrad);
#endif
}

/* Uebertraegt alle Einstellungen auf den Bildsensor.
   Waehrend der Sensor umgestellt wird, holt kein anderer Task ein Bild
   (Mutex). Die Bildgroesse nur bei einer echten Aenderung setzen - dabei
   wird der Sensor neu eingerichtet, das soll nicht bei jedem Verschieben
   eines Reglers passieren. Haengt die Kamera dabei, startet
   kameraUeberwachen() gleich neu; gespeichert ist die Einstellung dann
   schon und gilt nach dem Neustart.                                        */
void kameraEinstellen() {
  if (aufloesung > aufloesungMax) aufloesung = aufloesungMax;
  qualitaet = constrain(qualitaet, QUALITAET_MIN, QUALITAET_MAX);

  sensor_t *s = esp_camera_sensor_get();
  if (!s) return;
  if (xSemaphoreTake(kameraSperre, pdMS_TO_TICKS(KAMERA_HAENGT_MS)) != pdTRUE) return;
  if (s->status.framesize != AUFLOESUNGEN[aufloesung].groesse) {
    s->set_framesize(s, AUFLOESUNGEN[aufloesung].groesse);
  }
  s->set_quality(s, qualitaet);
  s->set_vflip(s, gedreht ? 1 : 0);      // 180 Grad = senkrecht und waagerecht spiegeln
  s->set_hmirror(s, gedreht ? 1 : 0);
  s->set_brightness(s, helligkeit);
  s->set_contrast(s, kontrast);
  s->set_saturation(s, saettigung);
  s->set_ae_level(s, belichtung);        // wirkt bei automatischer Belichtung als Korrektur
  s->set_wb_mode(s, lichtsituation);     // 0 = automatischer Weissabgleich
  xSemaphoreGive(kameraSperre);

  lichtSetzen();
}

void kameraStandard() {
  aufloesung     = AUFLOESUNG_STANDARD;
  qualitaet      = QUALITAET_STANDARD;
  gedreht        = false;
  helligkeit     = 0;
  kontrast       = 0;
  saettigung     = 0;
  belichtung     = 0;
  lichtsituation = 0;
  licht          = 0;
}

/* Laden und Speichern im NVS (Non-Volatile Storage), einem Schluessel-Wert-
   Speicher im Flash. Anders als das nachgebildete EEPROM des ESP8266
   verteilt NVS die Schreibzugriffe selbst ueber mehrere Sektoren
   (Wear Leveling) und schont so den Flash.
   Gespeichert wird die Bildgroesse selbst, nicht ihre Stelle in der Liste -
   so passt der Wert auch dann noch, wenn sich die Liste aendert. Eine
   Groesse, die es nicht (mehr) gibt, wird zum Standard.                    */
void einstellungenLaden() {
  einstellungen.begin("kamera", false);  // false = lesen und schreiben; legt den Bereich beim ersten Start an
  uint8_t groesse = einstellungen.getUChar("groesse", AUFLOESUNGEN[AUFLOESUNG_STANDARD].groesse);
  qualitaet      = einstellungen.getUChar("qualitaet", QUALITAET_STANDARD);
  gedreht        = einstellungen.getBool("gedreht", false);
  helligkeit     = constrain(einstellungen.getChar("hell", 0), -2, 2);
  kontrast       = constrain(einstellungen.getChar("kontrast", 0), -2, 2);
  saettigung     = constrain(einstellungen.getChar("saett", 0), -2, 2);
  belichtung     = constrain(einstellungen.getChar("belicht", 0), -2, 2);
  lichtsituation = constrain(einstellungen.getUChar("wb", 0), 0, 4);
  licht          = constrain(einstellungen.getUChar("licht", 0), 0, LICHT_MAX_PROZENT);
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
  einstellungen.putChar("hell", helligkeit);
  einstellungen.putChar("kontrast", kontrast);
  einstellungen.putChar("saett", saettigung);
  einstellungen.putChar("belicht", belichtung);
  einstellungen.putUChar("wb", lichtsituation);
  einstellungen.putUChar("licht", licht);
  einstellungen.end();
}

/* Warum der Kameraknoten zuletzt neu gestartet ist - NULL bei einem
   normalen Start (Strom an, Reset-Taste, Upload). kameraZuruecksetzen wird
   true, wenn der Neustart von einer Kamera-Einstellung kommen koennte:
   Dann wird mit Standardbild gestartet, sonst wiederholte sich der Absturz
   bei jedem Start. Bei Unterspannung geht dabei auch die Blitz-LED aus.   */
const char *neustartGrund(bool &kameraZuruecksetzen) {
  uint32_t marke = neustartMarke;
  neustartMarke = 0;
  kameraZuruecksetzen = true;
  switch (esp_reset_reason()) {
    case ESP_RST_SW:
      if (marke == MARKE_KAMERA_HING) return "Kamera hing";
      kameraZuruecksetzen = false;
      if (marke == MARKE_WLAN_WEG) return "WLAN weg";
      return NULL;
    case ESP_RST_PANIC:    return "Absturz";
    case ESP_RST_INT_WDT:
    case ESP_RST_TASK_WDT:
    case ESP_RST_WDT:      return "Watchdog";
    case ESP_RST_BROWNOUT: return "Unterspannung";
    default:
      kameraZuruecksetzen = false;
      return NULL;
  }
}

bool kameraStarten() {
  hatPsram = psramFound();

  camera_config_t config = {};   // alles auf 0 - sonst stehen in nicht gesetzten Feldern Zufallswerte
  config.ledc_channel = LEDC_CHANNEL_0;   // erzeugt den Kameratakt XCLK
  config.ledc_timer   = LEDC_TIMER_0;
  config.pin_d0       = Y2_GPIO_NUM;
  config.pin_d1       = Y3_GPIO_NUM;
  config.pin_d2       = Y4_GPIO_NUM;
  config.pin_d3       = Y5_GPIO_NUM;
  config.pin_d4       = Y6_GPIO_NUM;
  config.pin_d5       = Y7_GPIO_NUM;
  config.pin_d6       = Y8_GPIO_NUM;
  config.pin_d7       = Y9_GPIO_NUM;
  config.pin_xclk     = XCLK_GPIO_NUM;
  config.pin_pclk     = PCLK_GPIO_NUM;
  config.pin_vsync    = VSYNC_GPIO_NUM;
  config.pin_href     = HREF_GPIO_NUM;
  config.pin_sccb_sda = SIOD_GPIO_NUM;
  config.pin_sccb_scl = SIOC_GPIO_NUM;
  config.pin_pwdn     = PWDN_GPIO_NUM;
  config.pin_reset    = RESET_GPIO_NUM;
  config.xclk_freq_hz = XCLK_HZ;
  config.pixel_format = PIXFORMAT_JPEG;   // die JPEG-Kompression erledigt der Sensor selbst

  if (hatPsram) {
    /* Die Bildpuffer werden einmalig nach dieser Groesse angelegt. Darum
       wird bewusst mit der groesstmoeglichen Aufloesung initialisiert und
       gleich danach in kameraEinstellen() auf die gewaehlte gewechselt: So
       passt spaeter jede waehlbare Groesse in die vorhandenen Puffer, und
       beim Umschalten muss nie Speicher nachgefordert werden. Genau daran
       scheitern viele ESP32-CAM-Projekte im laufenden Betrieb.             */
    config.frame_size   = FRAMESIZE_UXGA;
    config.jpeg_quality = QUALITAET_MIN;
    /* Zwei Puffer im Wechsel (Double Buffering): Waehrend einer
       uebertragen wird, fuellt die Kamera bereits den anderen.             */
    config.fb_count     = 2;
    config.fb_location  = CAMERA_FB_IN_PSRAM;
    /* Immer das neueste Bild statt der Reihe nach. Verhindert, dass sich
       bei langsamer Verbindung alte Bilder stauen und das Livebild der
       Wirklichkeit hinterherlaeuft.                                        */
    config.grab_mode    = CAMERA_GRAB_LATEST;
  } else {
    // Notbetrieb ohne PSRAM: ein kleiner Puffer im internen RAM
    config.frame_size   = FRAMESIZE_SVGA;
    config.jpeg_quality = QUALITAET_STANDARD;
    config.fb_count     = 1;
    config.fb_location  = CAMERA_FB_IN_DRAM;
    config.grab_mode    = CAMERA_GRAB_WHEN_EMPTY;
    aufloesungMax       = AUFLOESUNG_OHNE_PSRAM;
    Serial.println("WARNUNG: Kein PSRAM - hoechstens 800 x 600. In der IDE PSRAM auf \"Enabled\" stellen.");
  }

  esp_err_t err = esp_camera_init(&config);
  if (err != ESP_OK) {
    Serial.printf("Kamera-Fehler 0x%x - Flachbandkabel der Kamera pruefen\n", err);
    return false;
  }
  kameraEinstellen();
  return true;
}

/* ---------------------------------------------------------------------------
   PUSH-MELDUNGEN (NTFY)

       Anlass                       Inhalt         Dringlichkeit
       ---------------------------  -------------  -------------
       Klingelknopf gedrueckt       Text und Foto  hoch (4)
       Hauptknoten meldet ALARM     Text und Foto  dringend (5)
       Hauptknoten antwortet nicht  nur Text       hoch (4)
   --------------------------------------------------------------------------- */

bool pushAktiv() { return NTFY_THEMA[0] != '\0'; }

// Aus loop() aufrufen. Ist die Warteschlange voll, wird verworfen statt
// gewartet - eine verlorene Meldung ist besser als ein stehendes loop().
void pushAusloesen(PushArt art) {
  if (!pushWarteschlange) return;
  uint8_t a = art;
  xQueueSend(pushWarteschlange, &a, 0);
}

/* Sendet eine Meldung an ntfy und liefert den HTTP-Statuscode zurueck.
   200 heisst angenommen, 429 zu viele Meldungen in kurzer Zeit, negative
   Werte sind Fehler der Verbindung selbst, etwa kein Internet.

   Titel, Symbol (tags), Dringlichkeit (priority) und Klickziel (click)
   stehen als Parameter in der URL. Mit Foto wird das JPEG per PUT als
   Anhang hochgeladen und der Text als Parameter "message" mitgegeben;
   ohne Foto ist der Text der Inhalt eines POST. Antippen der Meldung
   oeffnet das Dashboard - das klappt im eigenen WLAN.

   Das Zertifikat von ntfy.sh wird nicht geprueft (setInsecure). Die
   Verbindung ist trotzdem verschluesselt (TLS), aber nicht gegen jemanden
   geschuetzt, der sich gezielt dazwischenschaltet (Man-in-the-Middle).
   Fuer ein Funktionsmuster vertretbar; sauber waere, das Wurzelzertifikat
   der Zertifizierungsstelle mit setCACert() zu hinterlegen.               */
int ntfySenden(const char *titel, const char *text, const char *tags, uint8_t prio,
               const uint8_t *bild, size_t bildLaenge) {
  WiFiClientSecure client;
  client.setInsecure();
  HTTPClient http;

  String dashboard = String("http://") + WiFi.localIP().toString();
  String url = String(NTFY_SERVER) + "/" + NTFY_THEMA +
               "?title="    + urlKodiert(titel) +
               "&tags="     + tags +
               "&priority=" + String(prio) +
               "&click="    + urlKodiert(dashboard.c_str());
  if (bild) url += "&filename=bild.jpg&message=" + urlKodiert(text);

  if (!http.begin(client, url)) return -1;
  http.setTimeout(15000);
  int code = bild ? http.PUT((uint8_t *)bild, bildLaenge)
                  : http.POST((uint8_t *)text, strlen(text));
  http.end();
  return code;
}

/* Der Push-Task. Er wartet blockierend auf die Warteschlange und
   verbraucht dabei keine Rechenzeit, bis eine Meldung anliegt.             */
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

    const char *titel;
    const char *text;
    const char *tags;          // Symbol in der App
    uint8_t     prio;          // 3 normal, 4 hoch, 5 dringend (lauter, laenger)
    bool        mitFoto = true;
    switch (art) {
      case PUSH_KLINGEL:
        titel = "Es hat geklingelt";
        text  = "Jemand steht vor der Tür.";
        tags  = "bell";            prio = 4;
        break;
      case PUSH_ALARM:
        titel = "ALARM";
        text  = "Die Alarmanlage hat ausgelöst.";
        tags  = "rotating_light";  prio = 5;
        break;
      default:
        titel = "Alarmanlage nicht erreichbar";
        text  = "Der Kameraknoten bekommt keine Meldungen mehr vom Hauptknoten.";
        tags  = "warning";         prio = 4;
        mitFoto = false;
        break;
    }

    // Uhrzeit anhaengen. Den Link zum Dashboard traegt die Meldung selbst.
    char zeile[160];
    if (zeitBekannt()) {
      char uhr[8];
      uhrzeitText(time(nullptr), uhr, sizeof(uhr));
      snprintf(zeile, sizeof(zeile), "%s (%s Uhr)", text, uhr);
    } else {
      snprintf(zeile, sizeof(zeile), "%s", text);
    }

    /* Foto kopieren und den Kamerapuffer sofort zurueckgeben. Das Hochladen
       dauert, und so lange fehlte dem Livebild sonst einer seiner Puffer.
       Ohne PSRAM hat die Kamera nur einen Puffer im Modus GRAB_WHEN_EMPTY,
       der womoeglich ein altes Bild enthaelt - dann wird das erste Bild
       verworfen und ein frisches geholt. Reicht der Speicher fuer die Kopie
       nicht, geht die Meldung eben ohne Foto raus.                          */
    uint8_t *bild = NULL;
    size_t   bildLaenge = 0;
    if (mitFoto) {
      camera_fb_t *fb = bildHolen();
      if (fb && !hatPsram) {
        esp_camera_fb_return(fb);
        fb = bildHolen();
      }
      if (fb) {
        bild = (uint8_t *)(hatPsram ? ps_malloc(fb->len) : malloc(fb->len));
        if (bild) {
          memcpy(bild, fb->buf, fb->len);
          bildLaenge = fb->len;
        }
        esp_camera_fb_return(fb);
      }
    }

    ergebnis.code = ntfySenden(titel, zeile, tags, prio, bild, bildLaenge);
    free(bild);
    if (pushOk(ergebnis.code)) Serial.printf("Push \"%s\": gesendet\n", titel);
    else                       Serial.printf("Push \"%s\": FEHLER (%d)\n", titel, ergebnis.code);
    xQueueSend(pushErgebnisse, &ergebnis, 0);
  }
}

/* In loop(): Ergebnisse aus dem Push-Task uebernehmen. Die Ereignisliste
   wird nur aus loop() heraus beschrieben - so braucht sie keinen Mutex.
   Fehlschlaege kommen in die Ereignisliste, gesendete Meldungen nur in den
   Monitor.                                                                 */
void pushErgebnisseAuswerten() {
  if (!pushErgebnisse) return;
  PushErgebnis e;
  while (xQueueReceive(pushErgebnisse, &e, 0) == pdTRUE) {
    letzterPushCode = e.code;
    if (pushOk(e.code)) continue;

    char text[64];
    if (e.code == 0) snprintf(text, sizeof(text), "Push: ntfy FEHLER (kein WLAN)");
    else             snprintf(text, sizeof(text), "Push: ntfy FEHLER (Code %d)", e.code);
    ereignisMerken(text);
  }
}

// Kurzer Text fuers Dashboard: Wie ist die letzte Meldung ausgegangen?
String pushStatusText() {
  if (!pushAktiv())             return "aus";
  if (letzterPushCode == 1)     return "bereit";
  if (pushOk(letzterPushCode))  return "ok";
  if (letzterPushCode == 0)     return "kein WLAN";
  return "Fehler " + String(letzterPushCode);
}

void pushStarten() {
  if (!pushAktiv()) {
    Serial.println("Push aus - NTFY_THEMA in zugangsdaten.h ist leer");
    return;
  }
  pushWarteschlange = xQueueCreate(5, sizeof(uint8_t));
  pushErgebnisse    = xQueueCreate(5, sizeof(PushErgebnis));
  /* 16 kB Stack, weil der TLS-Verbindungsaufbau einige Kilobyte braucht -
     die ueblichen 4 kB reichen nicht. Prioritaet 1 wie loop(): Livebild
     und Bedienung haben Vorrang, eine Meldung darf eine Sekunde warten.    */
  xTaskCreate(pushAufgabe, "push", 16384, NULL, 1, NULL);
  Serial.printf("Push aktiv: ntfy, Thema %s\n", NTFY_THEMA);
}

/* ---------------------------------------------------------------------------
   VERBINDUNG ZUM HAUPTKNOTEN
   --------------------------------------------------------------------------- */

/* Der Hauptknoten meldet seinen Zustand alle 2 s (Heartbeat). Bleibt das
   laenger als LINK_TIMEOUT_MS aus, ist er aus, abgesteckt oder die Leitung
   ist unterbrochen - dann darf das Dashboard keinen alten Zustand mehr
   anzeigen.                                                                */
bool hauptknotenVerbunden() {
  return zustandBekannt && millis() - letzteZustandsMeldung < LINK_TIMEOUT_MS;
}

/* Uebernimmt einen gemeldeten Zustand. Ereignisse und Meldungen entstehen
   nur beim Wechsel (Flankenerkennung), nicht bei jedem Lebenszeichen -
   sonst kaeme waehrend eines Alarms alle 2 s eine neue Meldung.           */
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
  // Nur genau "Z:0" bis "Z:2" annehmen. Stoerungen auf der Leitung duerfen
  // weder einen falschen Zustand anzeigen noch als Lebenszeichen gelten.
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

/* Liest zeichenweise, was die UART bereits empfangen hat, und kehrt dann
   sofort zurueck (nicht blockierend). Der ESP32 hat drei echte
   Hardware-UARTs; UART0 bleibt fuer den seriellen Monitor, UART1 ist auf
   die Pins 13/14 gelegt. Zu lange Zeilen werden abgeschnitten.             */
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

/* ---------------------------------------------------------------------------
   KLINGEL

   Entprellung: Ein mechanischer Taster schliesst nicht sauber, sondern
   prellt einige Millisekunden lang zwischen offen und geschlossen. Gezaehlt
   wird deshalb erst, wenn der Knopf 30 ms stabil gedrueckt ist, und pro
   Druck nur einmal (Flankenauswertung), auch wenn jemand ihn festhaelt.
   Aufs Handy geht hoechstens eine Meldung je PUSH_KLINGEL_PAUSE_MS: Wer
   ungeduldig mehrmals klingelt, loest jedes Mal das Ding-Dong aus, aber
   nicht jedes Mal eine Meldung mit Foto.
   --------------------------------------------------------------------------- */

void klingelBedienen() {
  static bool          rohVorher     = false;
  static unsigned long rohSeit       = 0;
  static bool          gedrueckt     = false;
  static unsigned long letzteKlingel = 0;
  static unsigned long letzterPush   = 0;
  static bool          schonGepusht  = false;

  bool roh = (digitalRead(PIN_KLINGEL) == LOW);   // aktiv LOW wegen Pull-up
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

/* ---------------------------------------------------------------------------
   WLAN
   --------------------------------------------------------------------------- */

/* Wartet bis zu 20 s auf das WLAN. Energiesparen bleibt aus: Im Sparmodus
   legt sich das Funkmodul zwischen den Beacon-Intervallen des Routers
   schlafen. Das erzeugt Antwortzeiten im dreistelligen Millisekunden-
   bereich, der Stream stockt und reisst nach einer Weile ab. Die
   Sendeleistung laesst sich erst setzen, wenn das WLAN laeuft, also nach
   WiFi.begin().                                                            */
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

/* Wechselt von der automatisch vergebenen Adresse auf FESTE_IP. Router,
   Netzmaske und DNS werden aus der automatischen Vergabe uebernommen.
   Liegt FESTE_IP nicht im Netz dieses WLANs - erkennbar daran, dass der
   Netzanteil (Adresse UND Netzmaske) abweicht -, bleibt alles, wie es ist.
   Sonst waere das Dashboard gar nicht mehr erreichbar.                     */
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
    WiFi.config(IPAddress(), IPAddress(), IPAddress());   // 0.0.0.0 = wieder automatisch (DHCP)
    wlanVerbinden();
  }
}

// Laeuft im WLAN-Task, nicht in loop() - deshalb nur den Grund merken
void wlanGetrennt(WiFiEvent_t ereignis, WiFiEventInfo_t info) {
  wlanTrennGrund = info.wifi_sta_disconnected.reason;
}

// Die haeufigsten Gruende (IEEE 802.11 Reason Codes bzw. ESP-IDF-Codes ab 200)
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

/* Kuemmert sich auch um den Fall, dass das WLAN erst nach setup() steht.
   Nach einer Trennung steht der Grund in der Ereignisliste. Steht die
   Verbindung nach WLAN_NEU_MS nicht wieder, wird nachgeholfen - von allein
   verbindet der ESP32 nicht nach jedem Grund neu. Bleibt das WLAN
   WLAN_NEUSTART_MS lang ganz weg, startet der Knoten neu: Das faengt
   Zustaende ab, aus denen sich der Netzwerkstapel nicht mehr selbst
   erholt. Fuer ein Geraet, das unbeaufsichtigt laeuft, ist ein definierter
   Neustart besser als ein stiller Ausfall.                                 */
void wlanBedienen() {
  static bool          verbunden        = false;
  static bool          ersteVerbindung  = true;
  static bool          mdnsLaeuft       = false;
  static unsigned long letzteIpMeldung  = 0;
  static unsigned long letzteMessung    = 0;
  static unsigned long getrenntSeit     = 0;   // 0 = nicht getrennt
  static bool          trennungGemeldet = false;
  static unsigned long letzterVersuch   = 0;
  static unsigned long ohneWlanSeit     = 0;   // 0 = WLAN ist da

  bool jetztVerbunden = (WiFi.status() == WL_CONNECTED);

  // Beim ersten Verbinden - egal wann - feste IP und Uhrzeit einrichten
  if (jetztVerbunden && ersteVerbindung) {
    ersteVerbindung = false;
    if (FESTE_IP_NUTZEN) {
      festeIpUebernehmen();
      jetztVerbunden = (WiFi.status() == WL_CONNECTED);
    }
    // Uhrzeit per NTP (Network Time Protocol) - laeuft danach im Hintergrund weiter
    configTzTime(ZEITZONE, "pool.ntp.org", "time.nist.gov");
    wlanTrennGrund = 0;   // die Trennung beim Wechsel auf die feste IP zaehlt nicht
  }

  if (jetztVerbunden && millis() - letzteMessung >= 2000) {
    letzteMessung = millis();
    wlanSignal    = WiFi.RSSI();   // Received Signal Strength Indicator in dBm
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

  // Letzter Ausweg: Neustart nach langer Zeit ganz ohne WLAN
  if (jetztVerbunden) {
    ohneWlanSeit = 0;
  } else if (ohneWlanSeit == 0) {
    ohneWlanSeit = millis() | 1;
  } else if (millis() - ohneWlanSeit > WLAN_NEUSTART_MS) {
    Serial.println("WLAN kommt nicht zurueck - Neustart");
    neustartMarke = MARKE_WLAN_WEG;
    delay(100);
    ESP.restart();
  }

  if (jetztVerbunden && !verbunden) {
    Serial.print("Dashboard erreichbar unter: http://");
    Serial.println(WiFi.localIP());
    // mDNS (Multicast DNS): Name im lokalen Netz ohne eigenen DNS-Server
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

/* ---------------------------------------------------------------------------
   DASHBOARD (WEBSEITE)

   Die Bedienoberflaeche liegt als Zeichenkette im Programmspeicher und wird
   bei jedem Aufruf unveraendert ausgeliefert. Kein Dateisystem, keine
   externen Bibliotheken, keine Verbindung ins Internet: Die Seite laeuft
   auch in einem Netz ohne Internetzugang vollstaendig.

   Arbeitsteilung zwischen Browser und Mikrocontroller: Der ESP liefert nur
   Rohdaten als JSON und das Bild, die Darstellung uebernimmt der Browser
   per JavaScript. Das entlastet den Mikrocontroller spuerbar und ist die
   uebliche Aufteilung bei eingebetteten Webanwendungen. Der Browser fragt
   den Zustand alle 1,5 s ab (Polling).
   --------------------------------------------------------------------------- */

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
.zahlen button{margin-top:0}
.warnung{color:#ffb340}
.technik{font-size:13px;color:var(--leise);line-height:1.7;margin-top:8px;font-variant-numeric:tabular-nums}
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
  <label>Kompression: <span id="qual_w"></span><input id="qual" type="range" min="10" max="40"></label>
  <div class="hinweis">Kleinere Aufl&ouml;sung und mehr Kompression = fl&uuml;ssigeres Bild.</div>
  <label>Helligkeit: <span id="hell_w"></span><input id="hell" type="range" min="-2" max="2"></label>
  <label>Kontrast: <span id="kontr_w"></span><input id="kontr" type="range" min="-2" max="2"></label>
  <label>S&auml;ttigung: <span id="saett_w"></span><input id="saett" type="range" min="-2" max="2"></label>
  <label>Belichtung: <span id="belicht_w"></span><input id="belicht" type="range" min="-2" max="2"></label>
  <label>Lichtsituation<select id="wb"><option value="0">Automatisch</option><option value="1">Sonnig</option><option value="2">Bew&ouml;lkt</option><option value="3">B&uuml;ro (Leuchtstoff)</option><option value="4">Zuhause (Gl&uuml;hlampe)</option></select></label>
  <label>Licht (Blitz-LED): <span id="licht_w"></span> %<input id="licht" type="range" min="0" max="60"></label>
  <label class="haken"><input id="dreh" type="checkbox"> Bild um 180&deg; drehen</label>
  <div class="zahlen zwei" style="margin-top:12px"><button type="button" class="zweit" id="fotoKnopf">Foto speichern</button><button type="button" class="zweit" id="standardKnopf">Standardwerte</button></div>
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
  <div class="hinweis" id="meldung2"></div>
</details></div>
<div class="karte"><details id="technik"><summary>Technik</summary><div class="technik" id="technikText">...</div></details></div>
</main>
<script>
const $=id=>document.getElementById(id);

// Kamerabild. Es ist aus, bis es klingelt oder Alarm ist - dann geht es von
// selbst an und danach wieder aus. Von Hand eingeschaltet ("Jetzt ansehen",
// "Bild an") bleibt es an, bis man es ausschaltet.
//
// Zwei Arten, umschaltbar und im Browser gemerkt:
//  - Live: Das <img>-Element zeigt den MJPEG-Stream von Port 81 direkt an.
//    Zerlegen und Dekodieren erledigt der Browser selbst - das ist am
//    schnellsten und kommt auch mit grossen, langsam eintreffenden Bildern
//    zurecht. Jeder Stream traegt eine Kennung (?t=...). Der Kameraknoten
//    meldet unter /status, welcher Stream gerade laeuft und wie alt dessen
//    letztes Bild ist. Damit erkennt die Seite:
//      * unser Stream haengt (8 s kein Bild)       -> neu verbinden
//      * unser Stream ist beendet                   -> neu verbinden
//      * ein anderer Browser streamt schon (8 s)    -> Einzelbilder, alle
//        20 s ein neuer Versuch mit dem Stream
//  - Einzelbilder: das naechste Bild, sobald das vorige da ist.
// Ist der Tab verdeckt (anderes Fenster, Handy gesperrt), endet der Stream:
// Das spart Funkbandbreite und gibt ihn fuer andere Browser frei.
const bild=$('bild'),modus=$('modus');
const streamUrl='http://'+location.hostname+':81/stream';
let art='live',an=false,vonSelbst=false,einzeln=false;
let meinStream=0,liveSeit=0,einzelnSeit=0,pause=null;   // pause: Bild war an, als der Tab verdeckt wurde
try{art=localStorage.getItem('bildart')||'live';}catch(e){}

function liveStarten(){
  einzeln=false;
  meinStream=Math.floor(Math.random()*999999999)+1;   // Kennung dieses Streams
  liveSeit=Date.now();
  modus.textContent='Verbinde ...';
  bild.src=streamUrl+'?t='+meinStream;
}
function einzelnStarten(){
  einzeln=true;meinStream=0;einzelnSeit=Date.now();
  modus.textContent='Einzelbilder';
  einzelbild();
}
function einzelbild(){if(einzeln)bild.src='/capture?t='+Date.now();}   // ?t= verhindert ein Bild aus dem Browser-Cache
bild.onload=()=>{if(einzeln)setTimeout(einzelbild,50);};
bild.onerror=()=>{
  if(!an)return;
  if(einzeln){setTimeout(einzelbild,1000);return;}
  const s=meinStream;
  modus.textContent='Verbinde neu ...';
  setTimeout(()=>{if(an&&!einzeln&&meinStream===s)liveStarten();},2500);
};
// Aus den Einzelbildern heraus alle 20 s probieren, ob der Stream frei ist
setInterval(()=>{if(an&&art==='live'&&einzeln&&Date.now()-einzelnSeit>20000)liveStarten();},2000);

// Wird bei jedem Abruf von /status aufgerufen
function livePruefen(d){
  if(!an||einzeln||art!=='live')return;
  const seit=Date.now()-liveSeit;
  if(d.stream===meinStream){
    if(d.bildAlter>8000)liveStarten();                        // haengt: 8 s kein Bild
    else modus.textContent='Live · '+(d.fps/10).toFixed(1)+' B/s';
  }else if(d.stream===0){
    if(seit>4000)liveStarten();                               // beendet oder nie angekommen
  }else if(seit>8000){
    einzelnStarten();                                         // anderer Browser streamt
  }
}

function bildAn(selbst){
  if(an)return;
  if(document.hidden){pause={selbst:selbst};return;}         // erst, wenn der Tab wieder sichtbar ist
  an=true;vonSelbst=selbst;
  $('ruhe').hidden=true;$('anKnopf').textContent='Bild aus';
  if(art==='live')liveStarten();else einzelnStarten();
}
function bildAus(){
  an=false;einzeln=false;meinStream=0;pause=null;
  bild.removeAttribute('src');modus.textContent='';            // beendet auch die Verbindung zum Stream
  $('ruhe').hidden=false;$('anKnopf').textContent='Bild an';
}
document.addEventListener('visibilitychange',()=>{
  if(document.hidden){if(an){const s=vonSelbst;bildAus();pause={selbst:s};}}
  else if(pause){const s=pause.selbst;pause=null;bildAn(s);}
});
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

// Zustand, Klingel, Ereignisse und Technik
const namen=['Scharf','Freigegeben','ALARM'],klassen=['scharf','frei','alarm'];
function zeige(text,klasse){const s=$('status');s.textContent=text;s.className='status '+klasse;}
function wann(e){
  if(e.uhr)return e.uhr+' Uhr';
  const v=e.vor;
  return v<60?'vor '+v+' s':v<3600?'vor '+Math.floor(v/60)+' min':'vor '+Math.floor(v/3600)+' h';
}
function dauer(s){const t=Math.floor(s/86400),h=Math.floor(s/3600)%24,m=Math.floor(s/60)%60;return (t?t+' d ':'')+h+' h '+m+' min';}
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
    livePruefen(d);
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
      // textContent statt innerHTML: Text wird nie als HTML ausgefuehrt
      const li=document.createElement('li'),t=document.createElement('time'),s=document.createElement('span');
      t.textContent=wann(e);s.textContent=e.text;li.append(t,s);l.append(li);
    });
    if($('technik').open)$('technikText').innerHTML=
      'Laufzeit: '+dauer(d.laufzeit)+'<br>Livebild: '+(d.fps/10).toFixed(1)+' Bilder/s'+
      '<br>RAM frei: '+Math.round(d.heap/1024)+' kB &middot; PSRAM frei: '+Math.round(d.psram/1024)+' kB'+
      '<br>WLAN: '+(d.rssi?d.rssi+' dBm':'-')+' &middot; Push: '+d.push;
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

// Kamera-Einstellungen. Regler zeigen beim Ziehen den Wert und senden erst
// beim Loslassen - sonst loeste jeder Zwischenwert eine eigene Anfrage aus.
const regler=[['qual','qualitaet'],['hell','helligkeit'],['kontr','kontrast'],['saett','saettigung'],['belicht','belichtung'],['licht','licht']];
function kameraZeigen(k){
  const a=$('aufl');
  if(!a.options.length)k.namen.forEach((n,i)=>{if(i<=k.max)a.add(new Option(n,i));});
  a.value=k.aufloesung;$('wb').value=k.lichtsituation;$('dreh').checked=k.gedreht;$('licht').max=k.lichtMax;
  regler.forEach(([id,name])=>{$(id).value=k[name];$(id+'_w').textContent=k[name];});
}
function kameraSenden(extra){
  const d={aufloesung:$('aufl').value,lichtsituation:$('wb').value,gedreht:$('dreh').checked?1:0};
  regler.forEach(([id,name])=>{d[name]=$(id).value;});
  Object.assign(d,extra||{});
  fetch('/kamera',{method:'POST',headers:{'Content-Type':'application/x-www-form-urlencoded'},body:new URLSearchParams(d).toString()})
  .then(r=>r.json()).then(kameraZeigen);
}
fetch('/kamera').then(r=>r.json()).then(kameraZeigen);
regler.forEach(([id])=>{
  $(id).oninput=()=>{$(id+'_w').textContent=$(id).value;};
  $(id).onchange=()=>kameraSenden();
});
$('aufl').onchange=()=>kameraSenden();
$('wb').onchange=()=>kameraSenden();
$('dreh').onchange=()=>kameraSenden();
$('standardKnopf').onclick=()=>kameraSenden({standard:1});
$('fotoKnopf').onclick=()=>{const a=document.createElement('a');a.href='/capture?t='+Date.now();a.download='alarmanlage.jpg';a.click();};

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
</script></body></html>
)HTML";

/* ---------------------------------------------------------------------------
   HTTP-ENDPUNKTE (Port 80, WebServer in loop())

       Adresse          Methode      Zweck
       ---------------  -----------  ----------------------------------------
       /                GET          Bedienseite
       /status          GET          Zustand, Klingel, Ereignisse, Technik
       /capture         GET          Einzelbild als JPEG
       /freigeben       POST         Freigabe bzw. Alarm aus (pw)
       /kamera          GET / POST   Kamera-Einstellungen lesen / aendern
       /einstellungen   GET          geltende Zeiten, Push eingerichtet?
       /zeiten          POST         Freigabe- und Alarmzeiten (pw)
       /pin             POST         PIN am Tastenfeld (pw)
       :81/stream       GET          Livebild als MJPEG (stream.cpp), ?t=Kennung

   Veraendernde Zugriffe mit Passwort laufen ueber POST: Das Passwort steht
   dann im Inhalt der Anfrage und nicht in der Adresse - es landet weder im
   Browserverlauf noch in Protokollen von Zwischenstationen.
   --------------------------------------------------------------------------- */

void handleRoot() {
  server.send_P(200, "text/html", SEITE);
}

/* Einzelbild - fuer die Art "Einzelbilder", den Knopf "Foto speichern" und
   als Rueckfall, wenn der Stream nicht geht. Nagle-Algorithmus aus wie
   beim Stream (siehe stream.cpp): Sonst wartet das letzte Stueck jedes
   Bildes oft bis zu 200 ms auf die Bestaetigung des Browsers.              */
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
  esp_camera_fb_return(fb);              // Puffer zwingend zurueckgeben
}

void handleStatus() {
  /* Stream-Angaben fuer die Ueberwachung im Browser. Erst den Zeitpunkt des
     letzten Bildes lesen, dann millis(): Andersherum koennte der Stream-Task
     dazwischen ein neues Bild melden, und die Differenz liefe unter null.  */
  uint32_t kennung  = streamKennung;
  uint32_t letztes  = streamLetztesBild;
  uint32_t jetzt    = millis();
  uint32_t bildAlter = (kennung && jetzt > letztes) ? jetzt - letztes : 0;

  String json = "{\"zustand\":" + String(anlagenZustand) +
                ",\"stream\":" + String(kennung) +
                ",\"bildAlter\":" + String(bildAlter) +
                ",\"verbunden\":" + (hauptknotenVerbunden() ? "true" : "false") +
                ",\"klingel\":" + (klingelAktiv ? "true" : "false") +
                ",\"rssi\":" + String((int)wlanSignal) +
                ",\"fps\":" + String(streamBilderMal10) +
                ",\"heap\":" + String(ESP.getFreeHeap()) +
                ",\"psram\":" + String(ESP.getFreePsram()) +
                ",\"laufzeit\":" + String(millis() / 1000) +
                ",\"push\":\"" + pushStatusText() + "\"" +
                ",\"ereignisse\":[";
  // neuestes zuerst: im Ringpuffer rueckwaerts ab der Schreibstelle
  for (uint8_t k = 0; k < ereignisAnzahl; k++) {
    const Ereignis &e = ereignisse[(ereignisSchreib + EREIGNIS_MAX - 1 - k) % EREIGNIS_MAX];
    char uhr[8] = "";
    if (e.zeit) uhrzeitText(e.zeit, uhr, sizeof(uhr));
    if (k) json += ",";
    json += "{\"vor\":" + String((millis() - e.ms) / 1000) +
            ",\"uhr\":\"" + uhr + "\",\"text\":\"" + e.text + "\"}";
  }
  json += "]}";
  server.sendHeader("Cache-Control", "no-store");
  server.send(200, "application/json", json);
}

/* Prueft das Passwort aus dem Formular (Feld "pw"). Wie am Tastenfeld:
   Nach PW_MAX_FEHLVERSUCHE falschen Passwoertern ist alles, was ein
   Passwort braucht, PW_SPERRE_MS lang gesperrt - sonst liesse es sich aus
   dem WLAN heraus automatisiert durchprobieren (Brute Force). Bei false
   ist die Antwort an den Browser schon gesendet.                          */
bool passwortPruefen() {
  if (pwGesperrt && millis() - pwGesperrtSeit < PW_SPERRE_MS) {
    server.send(429, "text/plain", "Zu viele Fehlversuche - bitte spaeter erneut");
    return false;
  }
  pwGesperrt = false;

  if (!gleich(server.arg("pw").c_str(), DASHBOARD_PW)) {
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

/* Freigabe aus dem Dashboard. Der Knoten entscheidet nicht selbst, sondern
   leitet nur weiter: Die eigentliche Zustandsaenderung nimmt der
   Hauptknoten vor. Antwortet der nicht, sagt die Seite das ehrlich, statt
   eine Freigabe zu bestaetigen, die nie ankam.                             */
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
                ",\"helligkeit\":" + String(helligkeit) +
                ",\"kontrast\":" + String(kontrast) +
                ",\"saettigung\":" + String(saettigung) +
                ",\"belichtung\":" + String(belichtung) +
                ",\"lichtsituation\":" + String(lichtsituation) +
                ",\"licht\":" + String(licht) +
                ",\"lichtMax\":" + String(LICHT_MAX_PROZENT) +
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

/* Liest eine Zahl aus der Anfrage und haelt sie in Grenzen. Eingaben aus
   dem Netz sind grundsaetzlich als unvertrauenswuerdig zu behandeln, auch
   wenn sie aus der eigenen Bedienseite zu kommen scheinen: Die Adresse
   laesst sich von Hand aufrufen und mit beliebigen Werten bestuecken.      */
long argZahl(const char *name, long unten, long oben, long bisher) {
  if (!server.hasArg(name)) return bisher;
  return constrain(server.arg(name).toInt(), unten, oben);
}

// GET: aktuelle Einstellungen. POST: aendern, anwenden, im Flash speichern.
void handleKamera() {
  if (server.method() == HTTP_POST) {
    if (server.hasArg("standard")) {
      kameraStandard();
    } else {
      aufloesung     = argZahl("aufloesung", 0, aufloesungMax, aufloesung);
      qualitaet      = argZahl("qualitaet", QUALITAET_MIN, QUALITAET_MAX, qualitaet);
      helligkeit     = argZahl("helligkeit", -2, 2, helligkeit);
      kontrast       = argZahl("kontrast", -2, 2, kontrast);
      saettigung     = argZahl("saettigung", -2, 2, saettigung);
      belichtung     = argZahl("belichtung", -2, 2, belichtung);
      lichtsituation = argZahl("lichtsituation", 0, 4, lichtsituation);
      licht          = argZahl("licht", 0, LICHT_MAX_PROZENT, licht);
      if (server.hasArg("gedreht")) gedreht = (server.arg("gedreht") == "1");
    }
    kameraEinstellen();
    einstellungenSpeichern();
    Serial.printf("Kamera: %s, Kompression %d, Helligkeit %d, Licht %d %%%s\n",
                  AUFLOESUNGEN[aufloesung].name, qualitaet, helligkeit, licht,
                  gedreht ? ", gedreht" : "");
  }
  kameraJson();
}

/* ---------------------------------------------------------------------------
   ANLAGE EINSTELLEN

   PIN und Zeiten liegen im Hauptknoten. Das Dashboard schickt sie ueber die
   serielle Verbindung hin und wartet kurz auf die Antwort (Anfrage-Antwort-
   Muster). Das Warten blockiert den Webserver hoechstens ANTWORT_WARTEN_MS
   - vertretbar, weil er ohnehin eine Anfrage nach der anderen bearbeitet.
   --------------------------------------------------------------------------- */

bool pinGueltig(const char *p) {
  uint8_t n = 0;
  while (n < 9 && p[n]) {
    char c = p[n];
    if (!((c >= '0' && c <= '9') || (c >= 'A' && c <= 'D'))) return false;
    n++;
  }
  return n >= 4 && n <= 8;
}

// GET: geltende Zeiten und ob Push eingerichtet ist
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
  long mind    = argZahl("mind", 0, 9999, 0);
  long hoechst = argZahl("hoechst", 0, 9999, 0);
  long alarm   = argZahl("alarm", 0, 9999, 0);
  char befehl[40];
  snprintf(befehl, sizeof(befehl), "ZEITEN:%ld,%ld,%ld", mind, hoechst, alarm);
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

/* ---------------------------------------------------------------------------
   DIAGNOSE

   Eine Zeile im seriellen Monitor alle DIAGNOSE_MS. Fuer die Fehlersuche
   die wichtigste Ausgabe: Ein stetig fallender freier Speicher deutet auf
   ein Speicherleck hin, ein RSSI schlechter als -70 dBm erklaert Ruckler,
   und "anlage weg" zeigt sofort, dass die Verbindung zum Hauptknoten
   unterbrochen ist.
   --------------------------------------------------------------------------- */

void diagnoseAusgeben() {
  static unsigned long letzte = 0;
  if (millis() - letzte < DIAGNOSE_MS) return;
  letzte = millis();
  Serial.printf("%s | %.1f B/s | RAM %u B | PSRAM %u B | WLAN %d dBm | Anlage %s | Push %s\n",
                AUFLOESUNGEN[aufloesung].name,
                streamBilderMal10 / 10.0,
                (unsigned)ESP.getFreeHeap(),
                (unsigned)ESP.getFreePsram(),
                (int)wlanSignal,
                hauptknotenVerbunden() ? "verbunden" : "weg",
                pushStatusText().c_str());
}

/* ---------------------------------------------------------------------------
   SETUP
   --------------------------------------------------------------------------- */

void setup() {
  Serial.begin(115200);
  delay(300);
  Serial.println("\n\nAlarmanlage Kameraknoten startet");

  pinMode(PIN_KLINGEL, INPUT_PULLUP);
  hauptLink.begin(9600, SERIAL_8N1, PIN_LINK_RX, PIN_LINK_TX);
  kameraSperre = xSemaphoreCreateMutex();

  // Nach einem Absturz mit Standardbild starten. Hat eine Kamera-Einstellung
  // den Absturz ausgeloest, wiederholt er sich sonst bei jedem Start.
  einstellungenLaden();
  bool kameraZuruecksetzen = false;
  const char *grund = neustartGrund(kameraZuruecksetzen);
  if (kameraZuruecksetzen) {
    Serial.printf("Letzter Neustart durch %s - Kamera auf Standard\n", grund);
    kameraStandard();
    einstellungenSpeichern();
  }

  lichtStarten();                    // vor kameraStarten(), das am Ende auch das Licht setzt
  if (!kameraStarten()) {
    Serial.println("Kamera laesst sich nicht starten - Neustart in 5 s");
    delay(5000);
    ESP.restart();
  }
  Serial.println("Kamera laeuft");

  WiFi.onEvent(wlanGetrennt, ARDUINO_EVENT_WIFI_STA_DISCONNECTED);
  WiFi.setHostname("alarmanlage-cam");
  WiFi.mode(WIFI_STA);               // nur Teilnehmer im WLAN, kein eigener Hotspot
  if (!wlanVerbinden()) {
    Serial.println("Noch kein WLAN - Dashboard vorerst nicht erreichbar, Klingel geht trotzdem");
    Serial.println("Stimmen WLAN_SSID und WLAN_PASSWORT? (nur 2,4-GHz-Netze)");
  }

  server.on("/", handleRoot);
  server.on("/capture", handleCapture);
  server.on("/status", handleStatus);
  server.on("/freigeben", HTTP_POST, handleFreigeben);
  server.on("/kamera", handleKamera);
  server.on("/einstellungen", HTTP_GET, handleEinstellungen);
  server.on("/zeiten", HTTP_POST, handleZeiten);
  server.on("/pin", HTTP_POST, handlePin);
  server.begin();
  streamStarten();
  Serial.println("Webserver laeuft");

  pushStarten();

  if (grund) {
    char text[48];
    if (kameraZuruecksetzen) snprintf(text, sizeof(text), "Neustart (%s), Kamera auf Standard", grund);
    else                     snprintf(text, sizeof(text), "Neustart (%s)", grund);
    ereignisMerken(text);
  } else {
    ereignisMerken("Kameraknoten gestartet");
  }
  wlanBedienen();   // feste IP, Uhrzeit, Adresse anzeigen - sobald das WLAN steht
}

/* ---------------------------------------------------------------------------
   HAUPTSCHLEIFE

   loop() laeuft als eigener FreeRTOS-Task auf Kern 1. Hier passiert alles,
   was nicht in einem Hintergrund-Task laufen soll: Dashboard-Anfragen,
   serielle Kommunikation, Klingelknopf, Netz- und Kameraueberwachung.
   Livebild (stream.cpp) und Push-Meldungen laufen in eigenen Tasks und
   bremsen loop() nicht aus. Keine Funktion hier wartet laenger als noetig
   - nur die Antwort des Hauptknotens auf neue Zeiten oder eine neue PIN
   (hoechstens ANTWORT_WARTEN_MS).
   --------------------------------------------------------------------------- */

void loop() {
  server.handleClient();
  linkBedienen();
  wlanBedienen();
  verbindungUeberwachen();
  klingelBedienen();
  pushErgebnisseAuswerten();
  kameraUeberwachen();
  diagnoseAusgeben();
}
