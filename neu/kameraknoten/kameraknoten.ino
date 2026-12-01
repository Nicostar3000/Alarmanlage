/* ===========================================================================
   ALARMANLAGE - KAMERAKNOTEN
   Lernfeld 7, Cyber-Physische Systeme
   Autoren:          Nico Arndt, Mats Packruhn (Klasse AIFS51)
   ---------------------------------------------------------------------------
   Board:            AI Thinker ESP32-CAM
   Partition Scheme: Huge APP (3MB No OTA/1MB SPIFFS)
   PSRAM:            Enabled
   Bibliotheken:     alle im Boardpaket esp32 enthalten, keine zusaetzliche
                     Installation noetig
   ---------------------------------------------------------------------------

   AUFGABE DES KNOTENS

   Der Kameraknoten ist die Mensch-Maschine-Schnittstelle der Anlage:

       SENSORIK          VERARBEITUNG          AKTORIK / AUSGABE
       ---------------   -------------------   ----------------------
       OV2640-Kamera     ESP32 (Dualcore)      Webdashboard im Browser
       Klingelknopf      zwei Webserver        Meldung an den Hauptknoten
                         WLAN-Stack            Push-Meldung aufs Handy (ntfy)

   Bewusste Entwurfsentscheidung: dieser Knoten enthaelt KEINE Alarmlogik.
   Er zeigt an, meldet und gibt Befehle weiter, mehr nicht. Faellt er aus,
   ueberwacht und alarmiert die Anlage unveraendert weiter - nur Bild und
   Fernfreigabe fehlen dann. Die sicherheitsrelevante Funktion haengt damit
   nicht an der unzuverlaessigsten Komponente der Kette, dem WLAN.

   ---------------------------------------------------------------------------
   WARUM EIN ZWEITES BOARD

   Der ESP8266 des Hauptknotens kann keine Kamera betreiben: ihm fehlen die
   parallele Kameraschnittstelle und der Arbeitsspeicher fuer Bildpuffer. Ein
   einzelnes VGA-Bild belegt als JPEG schon mehrere zehn Kilobyte, der
   ESP8266 hat insgesamt rund 40 kB freien Heap. Der ESP32-CAM bringt dagegen
   eine eigene Kameraschnittstelle, zwei Prozessorkerne und 4 MB PSRAM mit.

   ---------------------------------------------------------------------------
   VERKABELUNG

       Signal                     ESP32-CAM   verbunden mit
       -------------------------  ----------  --------------------
       Link RX                    GPIO13      ESP8266 D4 (TX)
       Link TX                    GPIO14      ESP8266 D3 (RX)
       Klingelknopf gegen GND     GPIO15
       Blitz-LED (auf der Platine) GPIO4
       Masse                      GND         GND des ESP8266
       Versorgung                 5V / GND    5V-Buchse des USB-Adapters
                                              (ESP32-CAM-MB)

   Sende- und Empfangsleitung sind gekreuzt: was der eine sendet, empfaengt
   der andere. Die gemeinsame Masse ist zwingend, sonst fehlt den Pegeln der
   Bezugspunkt und die Uebertragung funktioniert nicht, auch wenn beide
   Boards fuer sich laufen.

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
   NTFY_THEMA eintragen, Server ntfy.sh lassen, abonnieren. Fertig.

   Die Meldungen sind Komfort wie der ganze Knoten. Ohne Internet laufen
   Anlage und Dashboard unveraendert weiter, nur die Meldungen fehlen.

   ---------------------------------------------------------------------------
   ZUGANGSDATEN
   WLAN-Zugangsdaten, Dashboard-Passwort und ntfy-Thema stehen nicht im
   Sketch, sondern in secrets.h im selben Ordner. Die Datei ist von Git
   ausgenommen; als Vorlage dient secrets.example.h.
   =========================================================================== */

#include "esp_camera.h"
#include "esp_http_server.h"
#include "esp_timer.h"
#include <WiFi.h>
#include <WiFiClientSecure.h>
#include <HTTPClient.h>
#include <ESPmDNS.h>

/* ---------------------------------------------------------------------------
   KONFIGURATION
   --------------------------------------------------------------------------- */

/* Zugangsdaten stehen in secrets.h (nicht im Repository, siehe .gitignore).
   Vorlage: secrets.example.h kopieren, in secrets.h umbenennen, ausfuellen.
   Die Arduino IDE zeigt secrets.h als eigenen Reiter neben dem Sketch.     */
#include "secrets.h"

const char* MDNS_NAME     = "alarmanlage";  // ergibt http://alarmanlage.local

/* Push-Meldungen. Dieses Thema in der ntfy-App abonnieren. Leer lassen ("")
   schaltet die Meldungen ab. Ein eigenes Thema sollte lang und zufaellig
   sein, ein Name wie "alarmanlage" waere fuer jeden erratbar.              */
const char* NTFY_SERVER = "https://ntfy.sh";
const unsigned long PUSH_KLINGEL_PAUSE_MS = 15000;  // hoechstens eine
                                                    // Klingelmeldung je 15 s

/* Aufloesung beim Start. SVGA (800x600) ist ein brauchbarer Kompromiss aus
   Bildgroesse und Bildrate. Im Dashboard bis UXGA (1600x1200) umschaltbar. */
#define START_GROESSE   FRAMESIZE_SVGA

/* JPEG-Qualitaetsstufe, 10 = sehr gut bis 63 = grob.
   Der Wert ist der Quantisierungsfaktor: je hoeher, desto staerker werden
   die Frequenzanteile des Bildes zusammengefasst, desto kleiner die Datei
   und desto hoeher die erreichbare Bildrate. Unter 10 reisst bei grossen
   Aufloesungen der Ausgabepuffer, deshalb begrenzt der Code dort.          */
const int START_QUALITAET = 12;

/* Takt fuer die Kamera. Bei Bildstreifen oder Aussetzern auf 16000000
   verringern - manche Nachbauten der Platine sind bei 20 MHz grenzwertig. */
const int XCLK_HZ = 20000000;

const unsigned long KLINGEL_ANZEIGE_MS = 60000;  // Klingelmeldung im Dashboard
const unsigned long WLAN_NEUSTART_MS   = 45000;  // dann Selbstneustart

/* ---------------------------------------------------------------------------
   PINBELEGUNG
   --------------------------------------------------------------------------- */

const int PIN_KLINGEL = 15;   // Taster gegen GND, interner Pullup aktiv
const int PIN_LINK_RX = 13;   // vom ESP8266 D4
const int PIN_LINK_TX = 14;   // zum ESP8266 D3
const int PIN_BLITZ   = 4;    // weisse Leistungs-LED auf der Platine

/* Kameraanschluss des AI-Thinker-Moduls. Die Kamera liefert ihre Bilddaten
   parallel ueber acht Datenleitungen Y2 bis Y9 zuzueglich der Taktsignale
   PCLK, VSYNC und HREF. Konfiguriert wird sie ueber einen eigenen
   I2C-aehnlichen Bus (SCCB) an SIOD und SIOC. Diese Pins sind durch das
   Platinenlayout fest vorgegeben und nicht frei waehlbar.                  */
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

/* Zweite Hardware-UART des ESP32 fuer die Verbindung zum Hauptknoten.
   Anders als der ESP8266 hat der ESP32 drei echte UARTs und braucht keine
   Softwareloesung. UART0 bleibt fuer den seriellen Monitor frei.           */
HardwareSerial alarmLink(1);

httpd_handle_t webServer    = NULL;   // Port 80: Dashboard und Steuerung
httpd_handle_t streamServer = NULL;   // Port 81: nur das Livebild

/* ---------------------------------------------------------------------------
   GEMEINSAM GENUTZTE VARIABLEN

   Diese Variablen werden von mehreren FreeRTOS-Tasks gelesen und geschrieben:
   von loop() und von den beiden Webserver-Tasks, die auf unterschiedlichen
   Prozessorkernen laufen. Das Schluesselwort volatile verhindert, dass der
   Compiler Zugriffe wegoptimiert oder in Registern zwischenspeichert - sonst
   wuerde ein Task eine Aenderung des anderen moeglicherweise nie sehen.

   Alle gemeinsamen Werte sind hoechstens 32 Bit gross und werden vom ESP32
   in einem einzigen Maschinenbefehl geschrieben. Damit kann kein halb
   geschriebener Wert gelesen werden und ein Mutex ist nicht noetig. Bei
   zusammengesetzten Datentypen waere das anders.
   --------------------------------------------------------------------------- */

volatile uint8_t       anlagenZustand    = 0;   // 0 SCHARF, 1 FREI, 2 ALARM
volatile unsigned long letzteMeldung     = 0;   // Zeitpunkt des letzten "Z:"
volatile bool          klingelAktiv      = false;
volatile unsigned long klingelZeit       = 0;
volatile bool          freigabeAnfordern = false;
volatile bool          neustartAnfordern = false;

/* Laufende Nummer der Streamverbindungen, siehe streamHandler().           */
volatile uint32_t streamGeneration = 0;
volatile bool     streamLaeuft     = false;
volatile uint16_t fpsMal10         = 0;   // Bildrate in Zehntelbildern/s
volatile uint16_t kameraFehler     = 0;   // Zaehler fehlgeschlagener Aufnahmen

volatile uint8_t       pwFehler    = 0;   // Fehlversuche am Dashboard
volatile unsigned long pwSperreBis = 0;

/* Push-Meldungen, siehe Abschnitt PUSH-MELDUNGEN.
   Die Warteschlange (Queue) ist von FreeRTOS selbst threadsicher und darf
   von verschiedenen Tasks ohne weitere Sperre benutzt werden.
   letzterPushCode: 0 = noch keine Meldung, 200 = angenommen, sonst Fehler. */
enum PushArt { PUSH_KLINGEL, PUSH_ALARM, PUSH_VERBINDUNG };
QueueHandle_t pushWarteschlange = NULL;
volatile int  letzterPushCode   = 0;

int  ledHelligkeit = 0;        // 0..255, Tastverhaeltnis der Blitz-LED
bool hatPsram      = false;

char   linkPuffer[48];         // festes Feld statt String, siehe Hauptknoten
size_t linkLaenge = 0;

/* Gilt der Hauptknoten als erreichbar?
   Er meldet alle zwei Sekunden seinen Zustand. Bleibt die Meldung laenger
   als acht Sekunden aus, ist entweder die Leitung unterbrochen oder der
   Knoten haengt. Das Dashboard zeigt dann ehrlich "nicht verbunden" statt
   einen veralteten Zustand weiterzuzeigen.                                 */
bool alarmVerbunden() {
  return letzteMeldung != 0 && millis() - letzteMeldung < 8000;
}

/* ---------------------------------------------------------------------------
   DASHBOARD

   Die Bedienoberflaeche liegt als Zeichenkette im Programmspeicher und wird
   bei jedem Aufruf unveraendert ausgeliefert. Kein Dateisystem, keine
   externen Bibliotheken, keine Verbindung ins Internet: die Seite laeuft
   auch in einem Netz ohne Internetzugang vollstaendig.

   Arbeitsteilung zwischen Browser und Mikrocontroller: Der ESP liefert nur
   Rohdaten als JSON und das Bild, die Darstellung uebernimmt der Browser.
   Das entlastet den Mikrocontroller spuerbar, weil er keine HTML-Seiten
   zusammensetzen muss, und ist die uebliche Aufteilung bei eingebetteten
   Webanwendungen.
   --------------------------------------------------------------------------- */

static const char SEITE[] = R"HTML(<!DOCTYPE html>
<html lang="de"><head>
<meta charset="utf-8"><meta name="viewport" content="width=device-width,initial-scale=1">
<title>Alarmanlage</title>
<style>
:root{--bg:#141416;--karte:#1f1f22;--karte2:#2a2a2e;--rand:#3a3a3f;--text:#f2f2f4;--grau:#9a9aa2;--blau:#3b82f6}
*{box-sizing:border-box}
body{font-family:system-ui,-apple-system,"Segoe UI",sans-serif;margin:0;padding:16px;background:var(--bg);color:var(--text)}
main{max-width:860px;margin:0 auto}
header{display:flex;justify-content:space-between;align-items:baseline;margin-bottom:14px;gap:12px;flex-wrap:wrap}
h1{font-size:22px;font-weight:600;margin:0}
h2{font-size:15px;font-weight:600;margin:0 0 14px;color:var(--grau);text-transform:uppercase;letter-spacing:.06em}
.karte{background:var(--karte);border:1px solid var(--rand);border-radius:14px;padding:18px;margin-bottom:16px}
#bildbox{position:relative;background:#000;border-radius:14px;overflow:hidden;border:1px solid var(--rand)}
img{width:100%;display:block;min-height:180px}
#fps{position:absolute;top:10px;right:10px;background:rgba(0,0,0,.65);padding:4px 10px;border-radius:999px;font-size:13px;font-variant-numeric:tabular-nums}
.status{font-weight:600;padding:5px 14px;border-radius:999px;font-size:14px;background:var(--karte2);color:var(--grau)}
.scharf{background:#17331f;color:#86e3a0}
.frei{background:#3a3310;color:#f0d873}
.alarm{background:#4a1818;color:#ff9c9c}
.klingel{background:#10293f;color:#8fc2ff;padding:12px 14px;border-radius:10px;margin-bottom:14px;font-weight:600}
.zeile{display:flex;justify-content:space-between;align-items:center;gap:14px;padding:9px 0;border-bottom:1px solid var(--rand)}
.zeile:last-child{border-bottom:none}
.zeile label{font-size:15px;flex:0 0 auto}
.zeile .wert{color:var(--grau);font-size:13px;min-width:42px;text-align:right;font-variant-numeric:tabular-nums}
.regler{display:flex;align-items:center;gap:10px;flex:1;justify-content:flex-end;max-width:62%}
input[type=range]{flex:1;min-width:90px;accent-color:var(--blau)}
select,input[type=password]{font-size:15px;padding:9px 11px;border-radius:9px;border:1px solid var(--rand);background:var(--karte2);color:var(--text)}
input[type=password]{width:100%}
button{font-size:15px;padding:11px 14px;border-radius:9px;border:none;background:var(--blau);color:#fff;font-weight:600;cursor:pointer}
button:disabled{opacity:.5;cursor:default}
button.neben{background:var(--karte2);color:var(--text);border:1px solid var(--rand)}
.knopfreihe{display:flex;gap:10px;margin-top:12px;flex-wrap:wrap}
.knopfreihe button{flex:1;min-width:140px}
.schalter{position:relative;width:48px;height:28px;flex:0 0 auto}
.schalter input{opacity:0;width:0;height:0}
.schieber{position:absolute;inset:0;background:var(--karte2);border:1px solid var(--rand);border-radius:999px;transition:.15s;cursor:pointer}
.schieber:before{content:"";position:absolute;width:20px;height:20px;left:3px;top:3px;background:var(--grau);border-radius:50%;transition:.15s}
.schalter input:checked + .schieber{background:var(--blau);border-color:var(--blau)}
.schalter input:checked + .schieber:before{transform:translateX(20px);background:#fff}
.gitter{display:grid;grid-template-columns:repeat(auto-fit,minmax(240px,1fr));gap:0 28px}
#meldung{color:var(--grau);font-size:14px;margin-top:10px;min-height:1.2em}
#technik{color:var(--grau);font-size:13px;margin-top:4px;font-variant-numeric:tabular-nums}
.hinweis{color:var(--grau);font-size:13px;margin-top:10px}
</style></head><body><main>

<header>
  <h1>Alarmanlage</h1>
  <span id="status" class="status">verbinde...</span>
</header>

<div id="bildbox">
  <img id="bild" alt="Kamerabild">
  <div id="fps">-</div>
</div>

<div class="karte" style="margin-top:16px">
  <div id="klingel" class="klingel" hidden>Es hat geklingelt</div>
  <h2>Tür freischalten</h2>
  <input id="pw" type="password" placeholder="Passwort" autocomplete="current-password">
  <div class="knopfreihe">
    <button id="knopf" type="button">Freischalten</button>
  </div>
  <div id="meldung"></div>
</div>

<div class="karte">
  <h2>Bild</h2>
  <div class="zeile">
    <label for="framesize">Auflösung</label>
    <select id="framesize" data-var="framesize"></select>
  </div>
  <div class="zeile">
    <label for="quality">Qualität</label>
    <div class="regler">
      <input type="range" id="quality" data-var="quality" min="10" max="63" step="1">
      <span class="wert" id="quality_w"></span>
    </div>
  </div>
  <div class="knopfreihe">
    <button type="button" class="neben" id="schnappschuss">Schnappschuss speichern</button>
    <button type="button" class="neben" id="standard">Standardwerte</button>
  </div>
  <div class="hinweis">Je höher die Auflösung, desto weniger Bilder pro Sekunde. Oben rechts im Bild siehst du, was gerade ankommt.</div>
</div>

<div class="karte">
  <h2>Einstellungen</h2>
  <div class="gitter" id="regler"></div>
</div>

<div class="karte">
  <h2>Technik</h2>
  <div id="technik">...</div>
</div>

</main>
<script>
const $ = id => document.getElementById(id);
const bild = $('bild');

/* Das Livebild kommt vom zweiten Webserver auf Port 81. Eine getrennte
   Verbindung ist noetig, weil der Stream seine Verbindung dauerhaft offen
   haelt - liefe er auf Port 80 mit, wuerde er das Dashboard blockieren. */
const streamUrl = location.protocol + '//' + location.hostname + ':81/stream';
let neustartTimer = null;

function streamStarten(){ clearTimeout(neustartTimer); bild.src = streamUrl + '?t=' + Date.now(); }
function streamStoppen(){ bild.removeAttribute('src'); }
bild.onerror = () => { clearTimeout(neustartTimer); neustartTimer = setTimeout(streamStarten, 2500); };

/* Bei verstecktem Tab wird der Stream angehalten. Das spart Funkbandbreite
   und Rechenzeit auf dem ESP, solange niemand hinschaut. */
document.addEventListener('visibilitychange', () => { document.hidden ? streamStoppen() : streamStarten(); });
streamStarten();

function setzen(name, wert){
  return fetch('/control?var=' + encodeURIComponent(name) + '&val=' + encodeURIComponent(wert), {cache:'no-store'});
}

/* Die Bedienelemente werden aus dieser Liste erzeugt statt einzeln im HTML
   ausgeschrieben. Eine neue Einstellung braucht damit nur eine Zeile hier
   und einen Zweig im Steuerungs-Handler des ESP. */
const felder = [
  {v:'brightness',     t:'Helligkeit',        typ:'range', min:-2, max:2},
  {v:'contrast',       t:'Kontrast',          typ:'range', min:-2, max:2},
  {v:'saturation',     t:'Sättigung',         typ:'range', min:-2, max:2},
  {v:'special_effect', t:'Effekt',            typ:'select', opt:['Kein','Negativ','Graustufen','Rotstich','Grünstich','Blaustich','Sepia']},
  {v:'awb',            t:'Weißabgleich',      typ:'schalter'},
  {v:'awb_gain',       t:'Weißabgleich auto', typ:'schalter'},
  {v:'wb_mode',        t:'Lichtsituation',    typ:'select', opt:['Automatik','Sonnig','Bewölkt','Glühlampe','Leuchtstoff']},
  {v:'aec',            t:'Belichtung auto',   typ:'schalter'},
  {v:'aec2',           t:'Belichtung fein',   typ:'schalter'},
  {v:'ae_level',       t:'Belichtung +/-',    typ:'range', min:-2, max:2},
  {v:'aec_value',      t:'Belichtungszeit',   typ:'range', min:0, max:1200},
  {v:'agc',            t:'Verstärkung auto',  typ:'schalter'},
  {v:'agc_gain',       t:'Verstärkung',       typ:'range', min:0, max:30},
  {v:'gainceiling',    t:'Verstärkung max',   typ:'range', min:0, max:6},
  {v:'bpc',            t:'Pixelfehler aus',   typ:'schalter'},
  {v:'wpc',            t:'Weißpunkt aus',     typ:'schalter'},
  {v:'raw_gma',        t:'Gammakorrektur',    typ:'schalter'},
  {v:'lenc',           t:'Randabdunklung aus',typ:'schalter'},
  {v:'hmirror',        t:'Spiegeln',          typ:'schalter'},
  {v:'vflip',          t:'Auf den Kopf',      typ:'schalter'},
  {v:'dcw',            t:'Skalierung',        typ:'schalter'},
  {v:'colorbar',       t:'Testbild',          typ:'schalter'},
  {v:'led_intensity',  t:'Licht',             typ:'range', min:0, max:255}
];

function reglerBauen(){
  const ziel = $('regler');
  ziel.innerHTML = '';
  for (const f of felder) {
    const zeile = document.createElement('div');
    zeile.className = 'zeile';
    const label = document.createElement('label');
    label.textContent = f.t;
    label.htmlFor = f.v;
    zeile.appendChild(label);

    if (f.typ === 'range') {
      const box = document.createElement('div');
      box.className = 'regler';
      const r = document.createElement('input');
      r.type = 'range'; r.id = f.v; r.min = f.min; r.max = f.max; r.step = 1;
      r.dataset.var = f.v;
      const w = document.createElement('span');
      w.className = 'wert'; w.id = f.v + '_w';
      // Anzeige beim Ziehen, Senden erst beim Loslassen: sonst wuerde jeder
      // Zwischenwert eine eigene Anfrage ausloesen.
      r.addEventListener('input', () => { w.textContent = r.value; });
      r.addEventListener('change', () => setzen(f.v, r.value));
      box.appendChild(r); box.appendChild(w);
      zeile.appendChild(box);
    } else if (f.typ === 'schalter') {
      const s = document.createElement('label');
      s.className = 'schalter';
      const c = document.createElement('input');
      c.type = 'checkbox'; c.id = f.v; c.dataset.var = f.v;
      c.addEventListener('change', () => setzen(f.v, c.checked ? 1 : 0));
      const sch = document.createElement('span');
      sch.className = 'schieber';
      s.appendChild(c); s.appendChild(sch);
      zeile.appendChild(s);
    } else {
      const sel = document.createElement('select');
      sel.id = f.v; sel.dataset.var = f.v;
      f.opt.forEach((name, i) => sel.add(new Option(name, i)));
      sel.addEventListener('change', () => setzen(f.v, sel.value));
      zeile.appendChild(sel);
    }
    ziel.appendChild(zeile);
  }
}
reglerBauen();

const qualitaet = $('quality');
qualitaet.addEventListener('input', () => { $('quality_w').textContent = qualitaet.value; });
qualitaet.addEventListener('change', () => setzen('quality', qualitaet.value));

const groesseFeld = $('framesize');
groesseFeld.addEventListener('change', () => {
  groesseFeld.disabled = true;
  setzen('framesize', groesseFeld.value)
    .then(() => { setTimeout(streamStarten, 400); })
    .finally(() => { groesseFeld.disabled = false; });
});

/* Die Liste der Aufloesungen kommt vom ESP und wird nicht im Browser
   festgeschrieben. So kann es keine Abweichung geben, wenn sich die
   Nummerierung in einer neuen Version der Kamerabibliothek verschiebt. */
function einstellungenLaden(){
  fetch('/einstellungen', {cache:'no-store'}).then(r => r.json()).then(d => {
    if (groesseFeld.options.length !== d.groessen.length) {
      groesseFeld.innerHTML = '';
      d.groessen.forEach(g => groesseFeld.add(new Option(g.t, g.v)));
    }
    groesseFeld.value = d.framesize;
    qualitaet.value = d.quality;
    $('quality_w').textContent = d.quality;
    for (const f of felder) {
      const el = $(f.v);
      if (!el || !(f.v in d)) continue;
      if (f.typ === 'schalter') el.checked = d[f.v] == 1;
      else {
        el.value = d[f.v];
        const w = $(f.v + '_w');
        if (w) w.textContent = el.value;
      }
    }
  }).catch(() => {});
}
einstellungenLaden();

$('standard').addEventListener('click', () => {
  fetch('/standard', {cache:'no-store'}).then(() => {
    einstellungenLaden();
    setTimeout(streamStarten, 400);
  });
});
$('schnappschuss').addEventListener('click', () => {
  const a = document.createElement('a');
  a.href = '/capture?t=' + Date.now();
  a.download = 'kamera.jpg';
  a.click();
});

const namen = ['Scharf','Freigegeben','ALARM'];
const klassen = ['scharf','frei','alarm'];
let statusLaeuft = false;

/* Zustandsabfrage alle zwei Sekunden. Die Sperre verhindert, dass sich
   Anfragen stapeln, wenn der ESP einmal langsamer antwortet. */
function status(){
  if (statusLaeuft) return;
  statusLaeuft = true;
  fetch('/status', {cache:'no-store'}).then(r => r.json()).then(d => {
    const s = $('status');
    if (!d.verbunden) { s.textContent = 'Anlage nicht verbunden'; s.className = 'status'; }
    else { s.textContent = namen[d.zustand] || '?'; s.className = 'status ' + (klassen[d.zustand] || ''); }
    $('klingel').hidden = !d.klingel;
    $('fps').textContent = d.fps.toFixed(1) + ' B/s';
    $('technik').textContent =
      d.aufloesung + ' · ' + d.fps.toFixed(1) + ' Bilder/s · ' +
      Math.round(d.heap/1024) + ' kB RAM · ' + Math.round(d.psram/1024) + ' kB PSRAM · WLAN ' + d.rssi + ' dBm · Push ' + d.push;
  }).catch(() => {
    const s = $('status');
    s.textContent = 'Kamera nicht erreichbar'; s.className = 'status';
  }).finally(() => { statusLaeuft = false; });
}
setInterval(status, 2000);
status();

$('knopf').addEventListener('click', () => {
  const pw = $('pw').value;
  if (!pw) { $('meldung').textContent = 'Bitte zuerst das Passwort eingeben.'; return; }
  $('knopf').disabled = true;
  fetch('/freigeben', {method:'POST', cache:'no-store',
    headers:{'Content-Type':'application/x-www-form-urlencoded'},
    body:'pw=' + encodeURIComponent(pw)})
    .then(r => r.text())
    .then(t => { $('meldung').textContent = t; status(); })
    .catch(() => { $('meldung').textContent = 'Kamera nicht erreichbar.'; })
    .finally(() => { $('knopf').disabled = false; });
});
$('pw').addEventListener('input', () => { $('meldung').textContent = ''; });
$('pw').addEventListener('keydown', e => { if (e.key === 'Enter') $('knopf').click(); });
</script>
</body></html>
)HTML";

/* ---------------------------------------------------------------------------
   HILFSFUNKTIONEN
   --------------------------------------------------------------------------- */

/* Dekodiert eine prozentkodierte Zeichenkette aus einer URL.
   Im Query-String duerfen nur bestimmte Zeichen unkodiert stehen. Alles
   andere wird als Prozentzeichen gefolgt von zwei Hexziffern uebertragen,
   ein Leerzeichen zusaetzlich als Pluszeichen. Ohne Dekodierung wuerde ein
   Passwort mit Sonderzeichen nie passen.                                   */
static void urlDekodieren(const char *ein, char *aus, size_t max) {
  size_t j = 0;
  for (size_t i = 0; ein[i] && j + 1 < max; i++) {
    if (ein[i] == '%' && isxdigit((unsigned char)ein[i + 1]) && isxdigit((unsigned char)ein[i + 2])) {
      char hex[3] = { ein[i + 1], ein[i + 2], 0 };
      aus[j++] = (char)strtol(hex, NULL, 16);
      i += 2;
    } else if (ein[i] == '+') {
      aus[j++] = ' ';
    } else {
      aus[j++] = ein[i];
    }
  }
  aus[j] = 0;
}

/* Das Gegenstueck: kodiert einen Text fuer die URL einer Push-Meldung.
   Buchstaben, Ziffern und - _ . ~ bleiben stehen, alles andere wird zu
   %XX. Umlaute bestehen in UTF-8 aus zwei Bytes und werden dadurch zu
   zwei solchen Gruppen, zum Beispiel das u-Umlaut zu %C3%BC.               */
static String urlKodiert(const char *text) {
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

static esp_err_t textAntwort(httpd_req_t *req, const char *status, const char *text) {
  httpd_resp_set_status(req, status);
  httpd_resp_set_type(req, "text/plain; charset=utf-8");
  httpd_resp_set_hdr(req, "Cache-Control", "no-store");
  return httpd_resp_send(req, text, HTTPD_RESP_USE_STRLEN);
}

/* Beendet einen laufenden Stream und wartet, bis er wirklich draussen ist.
   Noetig vor jeder Umkonfiguration des Bildsensors: der Stream-Task auf dem
   anderen Kern koennte sonst gerade mitten in einer Aufnahme stecken,
   waehrend die Aufloesung umgestellt wird. Maximal eine halbe Sekunde
   Wartezeit, danach wird ohnehin fortgefahren, damit ein haengender Task
   das Dashboard nicht dauerhaft blockiert.                                 */
static void streamAnhalten() {
  streamGeneration = streamGeneration + 1;
  for (int i = 0; i < 50 && streamLaeuft; i++) vTaskDelay(pdMS_TO_TICKS(10));
}

/* Auswahlliste der Aufloesungen.
   Die Zahlenwerte stammen aus der Aufzaehlung der Kamerabibliothek und
   werden nicht fest eingetragen. Verschiebt eine neue Version der
   Bibliothek die Nummerierung, bleibt die Zuordnung dadurch richtig.       */
struct GroesseName { framesize_t v; const char *t; };

static const GroesseName GROESSEN[] = {
  { FRAMESIZE_QQVGA, "160x120"   },
  { FRAMESIZE_QCIF,  "176x144"   },
  { FRAMESIZE_HQVGA, "240x176"   },
  { FRAMESIZE_QVGA,  "320x240"   },
  { FRAMESIZE_CIF,   "400x296"   },
  { FRAMESIZE_HVGA,  "480x320"   },
  { FRAMESIZE_VGA,   "640x480"   },
  { FRAMESIZE_SVGA,  "800x600"   },
  { FRAMESIZE_XGA,   "1024x768"  },
  { FRAMESIZE_HD,    "1280x720"  },
  { FRAMESIZE_SXGA,  "1280x1024" },
  { FRAMESIZE_UXGA,  "1600x1200" },
};
static const int GROESSEN_ANZAHL = sizeof(GROESSEN) / sizeof(GROESSEN[0]);

/* Ohne PSRAM reicht der interne Arbeitsspeicher nur bis SVGA. */
framesize_t maxGroesse() {
  return hatPsram ? FRAMESIZE_UXGA : FRAMESIZE_SVGA;
}

const char *groesseText(framesize_t v) {
  for (int i = 0; i < GROESSEN_ANZAHL; i++) if (GROESSEN[i].v == v) return GROESSEN[i].t;
  return "?";
}

/* ---------------------------------------------------------------------------
   PUSH-MELDUNGEN

       Anlass                       Inhalt         Dringlichkeit
       ---------------------------  -------------  -------------
       Klingelknopf gedrueckt       Text und Foto  hoch (4)
       Hauptknoten meldet ALARM     Text und Foto  dringend (5)
       Hauptknoten antwortet nicht  nur Text       hoch (4)

   Eine verschluesselte Verbindung (TLS) aufzubauen und ein Foto
   hochzuladen dauert ein bis drei Sekunden. In loop() wuerden so lange
   Klingel, Verbindung zum Hauptknoten und WLAN-Ueberwachung stehen. Gesendet
   wird deshalb in einem eigenen FreeRTOS-Task. loop() legt nur die Art der
   Meldung in eine Warteschlange und kehrt sofort zurueck - dasselbe Prinzip
   wie der Merker freigabeAnfordern, nur dass die Warteschlange mehrere
   Meldungen puffern kann.

   Der Push-Task laeuft auf Kern 0 mit niedrigster Prioritaet. Kern 1 bleibt
   damit ganz dem Livebild vorbehalten, und auf Kern 0 haben WLAN-Stack und
   Dashboard Vorrang. Die Rechenarbeit fuer die Verschluesselung bremst so
   weder Bild noch Bedienung aus.
   --------------------------------------------------------------------------- */

const int PUSH_KEIN_WLAN = -100;   // eigener Wert fuer letzterPushCode

bool pushAktiv() { return NTFY_THEMA[0] != '\0'; }

// Aus loop() aufrufen. Ist die Warteschlange voll, wird verworfen statt
// gewartet - eine verlorene Meldung ist besser als ein stehendes loop().
void pushAusloesen(PushArt art) {
  if (!pushWarteschlange) return;
  uint8_t a = (uint8_t)art;
  xQueueSend(pushWarteschlange, &a, 0);
}

// Kurzer Text fuer das Dashboard: Wie ist die letzte Meldung ausgegangen?
void pushText(char *ziel, size_t laenge) {
  int code = letzterPushCode;
  if (!pushAktiv())                   snprintf(ziel, laenge, "aus");
  else if (code == 0)                 snprintf(ziel, laenge, "bereit");
  else if (code >= 200 && code < 300) snprintf(ziel, laenge, "ok");
  else if (code == PUSH_KEIN_WLAN)    snprintf(ziel, laenge, "kein WLAN");
  else                                snprintf(ziel, laenge, "Fehler %d", code);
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
   Verbindung ist trotzdem verschluesselt, aber nicht gegen jemanden
   geschuetzt, der sich gezielt dazwischenschaltet (Man-in-the-Middle).
   Fuer ein Funktionsmuster vertretbar; sauber waere, das Wurzelzertifikat
   mit setCACert() zu hinterlegen.                                          */
static int ntfySenden(const char *titel, const char *text, const char *tags,
                      uint8_t prio, const uint8_t *bild, size_t bildLaenge) {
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
static void pushAufgabe(void *parameter) {
  uint8_t art;
  for (;;) {
    if (xQueueReceive(pushWarteschlange, &art, portMAX_DELAY) != pdTRUE) continue;

    if (WiFi.status() != WL_CONNECTED) {
      letzterPushCode = PUSH_KEIN_WLAN;
      Serial.println("Push: kein WLAN - Meldung verworfen");
      continue;
    }

    const char *titel;
    const char *text;
    const char *tags;          // Symbol in der App
    uint8_t     prio;          // 3 normal, 4 hoch, 5 dringend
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

    /* Foto kopieren und den Kamerapuffer sofort zurueckgeben. Das Hochladen
       dauert, und so lange fehlte dem Livebild sonst einer seiner Puffer.
       Ohne PSRAM hat die Kamera nur einen Puffer im Modus GRAB_WHEN_EMPTY,
       der womoeglich ein altes Bild enthaelt - dann wird das erste Bild
       verworfen und ein frisches geholt. Reicht der Speicher fuer die Kopie
       nicht, geht die Meldung eben ohne Foto raus.                          */
    uint8_t *bild = NULL;
    size_t   bildLaenge = 0;
    if (mitFoto) {
      camera_fb_t *fb = esp_camera_fb_get();
      if (fb && !hatPsram) {
        esp_camera_fb_return(fb);
        fb = esp_camera_fb_get();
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

    int code = ntfySenden(titel, text, tags, prio, bild, bildLaenge);
    free(bild);
    letzterPushCode = code;
    if (code >= 200 && code < 300) Serial.printf("Push \"%s\": gesendet\n", titel);
    else                           Serial.printf("Push \"%s\": FEHLER (%d)\n", titel, code);
  }
}

void pushStarten() {
  if (!pushAktiv()) {
    Serial.println("Push aus - NTFY_THEMA ist leer");
    return;
  }
  pushWarteschlange = xQueueCreate(5, sizeof(uint8_t));
  /* 16 kB Stack, weil der TLS-Verbindungsaufbau einige Kilobyte braucht -
     die ueblichen 4 kB reichen nicht. Prioritaet 1, Kern 0 - siehe oben.   */
  xTaskCreatePinnedToCore(pushAufgabe, "push", 16384, NULL, 1, NULL, 0);
  Serial.printf("Push aktiv: ntfy, Thema %s\n", NTFY_THEMA);
}

/* ---------------------------------------------------------------------------
   HTTP-ENDPUNKTE

       Adresse          Methode   Zweck
       ---------------  --------  ------------------------------------------
       /                GET       Bedienseite
       /status          GET       Zustand der Anlage als JSON
       /einstellungen   GET       alle Kamerawerte als JSON
       /control         GET       eine Einstellung setzen
       /standard        GET       Werkseinstellungen wiederherstellen
       /freigeben       POST      Tuer freischalten, Passwort im Rumpf
       /capture         GET       Einzelbild als JPEG
       :81/stream       GET       fortlaufendes Livebild

   Die Freigabe nutzt POST: das Passwort steht im Rumpf der Anfrage statt
   in der Adresse und landet damit weder im Browserverlauf noch in Logs.
   Die uebrigen Endpunkte nutzen GET, auch die Kamera-Einstellungen. Fuer
   ein Geraet im eigenen Netz ist das vertretbar und haelt den Code klein.
   --------------------------------------------------------------------------- */

static esp_err_t seiteHandler(httpd_req_t *req) {
  httpd_resp_set_type(req, "text/html; charset=utf-8");
  return httpd_resp_send(req, SEITE, HTTPD_RESP_USE_STRLEN);
}

static esp_err_t statusHandler(httpd_req_t *req) {
  sensor_t *s = esp_camera_sensor_get();
  char json[300];
  char push[24];
  pushText(push, sizeof(push));
  bool verbunden = alarmVerbunden();
  snprintf(json, sizeof(json),
           "{\"verbunden\":%s,\"zustand\":%d,\"klingel\":%s,"
           "\"aufloesung\":\"%s\",\"fps\":%.1f,\"heap\":%u,\"psram\":%u,\"rssi\":%d,"
           "\"push\":\"%s\"}",
           verbunden ? "true" : "false",
           verbunden ? (int)anlagenZustand : -1,
           klingelAktiv ? "true" : "false",
           s ? groesseText(s->status.framesize) : "?",
           fpsMal10 / 10.0,
           (unsigned)ESP.getFreeHeap(),
           (unsigned)ESP.getFreePsram(),
           (int)WiFi.RSSI(),
           push);
  httpd_resp_set_type(req, "application/json");
  httpd_resp_set_hdr(req, "Cache-Control", "no-store");
  return httpd_resp_send(req, json, HTTPD_RESP_USE_STRLEN);
}

static esp_err_t einstellungenHandler(httpd_req_t *req) {
  sensor_t *s = esp_camera_sensor_get();
  if (!s) return textAntwort(req, "500 Internal Server Error", "Kein Sensor.");

  char json[1024];
  int n = 0;
  n += snprintf(json + n, sizeof(json) - n, "{\"groessen\":[");
  bool erstes = true;
  for (int i = 0; i < GROESSEN_ANZAHL; i++) {
    if (GROESSEN[i].v > maxGroesse()) continue;
    n += snprintf(json + n, sizeof(json) - n, "%s{\"v\":%d,\"t\":\"%s\"}",
                  erstes ? "" : ",", (int)GROESSEN[i].v, GROESSEN[i].t);
    erstes = false;
  }
  n += snprintf(json + n, sizeof(json) - n,
      "],\"framesize\":%u,\"quality\":%u,\"brightness\":%d,\"contrast\":%d,"
      "\"saturation\":%d,\"special_effect\":%u,\"wb_mode\":%u,\"awb\":%u,"
      "\"awb_gain\":%u,\"aec\":%u,\"aec2\":%u,\"ae_level\":%d,\"aec_value\":%u,"
      "\"agc\":%u,\"agc_gain\":%u,\"gainceiling\":%u,\"bpc\":%u,\"wpc\":%u,"
      "\"raw_gma\":%u,\"lenc\":%u,\"hmirror\":%u,\"vflip\":%u,\"dcw\":%u,"
      "\"colorbar\":%u,\"led_intensity\":%d}",
      s->status.framesize, s->status.quality, s->status.brightness,
      s->status.contrast, s->status.saturation, s->status.special_effect,
      s->status.wb_mode, s->status.awb, s->status.awb_gain, s->status.aec,
      s->status.aec2, s->status.ae_level, s->status.aec_value, s->status.agc,
      s->status.agc_gain, s->status.gainceiling, s->status.bpc, s->status.wpc,
      s->status.raw_gma, s->status.lenc, s->status.hmirror, s->status.vflip,
      s->status.dcw, s->status.colorbar, ledHelligkeit);

  httpd_resp_set_type(req, "application/json");
  httpd_resp_set_hdr(req, "Cache-Control", "no-store");
  return httpd_resp_send(req, json, HTTPD_RESP_USE_STRLEN);
}

/* Setzt eine einzelne Kameraeinstellung.
   Alle Werte werden vor der Uebergabe an den Treiber begrenzt. Eingaben aus
   dem Netz sind grundsaetzlich als unvertrauenswuerdig zu behandeln, auch
   wenn sie aus der eigenen Bedienoberflaeche zu kommen scheinen: Die
   Adresse laesst sich von Hand aufrufen und mit beliebigen Werten
   bestuecken.                                                              */
static esp_err_t controlHandler(httpd_req_t *req) {
  char query[96] = {0};
  char name[24]  = {0};
  char wert[16]  = {0};
  if (httpd_req_get_url_query_str(req, query, sizeof(query)) != ESP_OK ||
      httpd_query_key_value(query, "var", name, sizeof(name)) != ESP_OK ||
      httpd_query_key_value(query, "val", wert, sizeof(wert)) != ESP_OK) {
    return textAntwort(req, "400 Bad Request", "var und val fehlen.");
  }

  int val = atoi(wert);
  sensor_t *s = esp_camera_sensor_get();
  if (!s) return textAntwort(req, "500 Internal Server Error", "Kein Sensor.");

  int res = 0;
  if (!strcmp(name, "framesize")) {
    if (val < 0) val = 0;
    if (val > (int)maxGroesse()) val = (int)maxGroesse();
    streamAnhalten();                 // erst das Bild stoppen, dann umbauen
    res = s->set_framesize(s, (framesize_t)val);
    Serial.printf("Aufloesung: %s\n", groesseText((framesize_t)val));
  }
  else if (!strcmp(name, "quality")) {
    if (val < 10) val = 10;           // darunter reisst bei grossen Bildern
    if (val > 63) val = 63;           // der Ausgabepuffer
    res = s->set_quality(s, val);
  }
  else if (!strcmp(name, "led_intensity")) {
    if (val < 0)   val = 0;
    if (val > 255) val = 255;
    ledHelligkeit = val;
    ledcWrite(PIN_BLITZ, val);        // Helligkeit ueber Pulsweitenmodulation
  }
  else if (!strcmp(name, "brightness"))     res = s->set_brightness(s, val);
  else if (!strcmp(name, "contrast"))       res = s->set_contrast(s, val);
  else if (!strcmp(name, "saturation"))     res = s->set_saturation(s, val);
  else if (!strcmp(name, "special_effect")) res = s->set_special_effect(s, val);
  else if (!strcmp(name, "wb_mode"))        res = s->set_wb_mode(s, val);
  else if (!strcmp(name, "awb"))            res = s->set_whitebal(s, val);
  else if (!strcmp(name, "awb_gain"))       res = s->set_awb_gain(s, val);
  else if (!strcmp(name, "aec"))            res = s->set_exposure_ctrl(s, val);
  else if (!strcmp(name, "aec2"))           res = s->set_aec2(s, val);
  else if (!strcmp(name, "ae_level"))       res = s->set_ae_level(s, val);
  else if (!strcmp(name, "aec_value"))      res = s->set_aec_value(s, val);
  else if (!strcmp(name, "agc"))            res = s->set_gain_ctrl(s, val);
  else if (!strcmp(name, "agc_gain"))       res = s->set_agc_gain(s, val);
  else if (!strcmp(name, "gainceiling"))    res = s->set_gainceiling(s, (gainceiling_t)val);
  else if (!strcmp(name, "bpc"))            res = s->set_bpc(s, val);
  else if (!strcmp(name, "wpc"))            res = s->set_wpc(s, val);
  else if (!strcmp(name, "raw_gma"))        res = s->set_raw_gma(s, val);
  else if (!strcmp(name, "lenc"))           res = s->set_lenc(s, val);
  else if (!strcmp(name, "hmirror"))        res = s->set_hmirror(s, val);
  else if (!strcmp(name, "vflip"))          res = s->set_vflip(s, val);
  else if (!strcmp(name, "dcw"))            res = s->set_dcw(s, val);
  else if (!strcmp(name, "colorbar"))       res = s->set_colorbar(s, val);
  else return textAntwort(req, "404 Not Found", "Unbekannte Einstellung.");

  if (res != 0) return textAntwort(req, "500 Internal Server Error", "Wert wurde nicht angenommen.");
  return textAntwort(req, "200 OK", "ok");
}

static esp_err_t standardHandler(httpd_req_t *req) {
  sensor_t *s = esp_camera_sensor_get();
  if (!s) return textAntwort(req, "500 Internal Server Error", "Kein Sensor.");

  streamAnhalten();
  s->set_framesize(s, START_GROESSE);
  s->set_quality(s, START_QUALITAET);
  s->set_brightness(s, 0);
  s->set_contrast(s, 0);
  s->set_saturation(s, 0);
  s->set_special_effect(s, 0);
  s->set_whitebal(s, 1);
  s->set_awb_gain(s, 1);
  s->set_wb_mode(s, 0);
  s->set_exposure_ctrl(s, 1);
  s->set_aec2(s, 0);
  s->set_ae_level(s, 0);
  s->set_aec_value(s, 300);
  s->set_gain_ctrl(s, 1);
  s->set_agc_gain(s, 0);
  s->set_gainceiling(s, (gainceiling_t)0);
  s->set_bpc(s, 0);
  s->set_wpc(s, 1);
  s->set_raw_gma(s, 1);
  s->set_lenc(s, 1);
  s->set_hmirror(s, 0);
  s->set_vflip(s, 0);
  s->set_dcw(s, 1);
  s->set_colorbar(s, 0);
  ledHelligkeit = 0;
  ledcWrite(PIN_BLITZ, 0);
  Serial.println("Standardwerte wiederhergestellt");
  return textAntwort(req, "200 OK", "ok");
}

/* Laufzeitunabhaengiger Passwortvergleich, wie pinStimmt() im Hauptknoten:
   es werden immer alle Zeichen verglichen, die Antwortzeit verraet also
   nicht, wie viele Zeichen am Anfang stimmen.                              */
static bool passwortStimmt(const char *eingegeben) {
  size_t laenge = strlen(DASHBOARD_PW);
  if (strlen(eingegeben) != laenge) return false;
  uint8_t unterschied = 0;
  for (size_t i = 0; i < laenge; i++) {
    unterschied |= (uint8_t)(eingegeben[i] ^ DASHBOARD_PW[i]);
  }
  return unterschied == 0;
}

/* Freigabe aus dem Dashboard.
   Der Knoten entscheidet nicht selbst, sondern leitet nur weiter: die
   eigentliche Zustandsaenderung nimmt der Hauptknoten vor. Antwortet der
   nicht, wird die Anfrage ehrlich abgelehnt, statt dem Benutzer eine
   Freigabe zu bestaetigen, die nie ankam.                                  */
static esp_err_t freigebenHandler(httpd_req_t *req) {
  // Sperre nach zu vielen Fehlversuchen, ueberlaufsicher verglichen
  if ((long)(pwSperreBis - millis()) > 0) {
    return textAntwort(req, "429 Too Many Requests",
                       "Zu viele Fehlversuche - bitte eine Minute warten.");
  }

  /* Rumpf der POST-Anfrage lesen, Format "pw=<url-kodiert>".
     Zu lange Rumpfe werden abgelehnt statt abgeschnitten.                  */
  char rumpf[128] = {0};
  char pwRoh[96]  = {0};
  char pw[96]     = {0};
  if (req->content_len >= sizeof(rumpf)) {
    return textAntwort(req, "400 Bad Request", "Anfrage zu lang.");
  }
  int gelesen = 0;
  while (gelesen < (int)req->content_len) {
    int n = httpd_req_recv(req, rumpf + gelesen, req->content_len - gelesen);
    if (n <= 0) return textAntwort(req, "400 Bad Request", "Anfrage unvollstaendig.");
    gelesen += n;
  }
  rumpf[gelesen] = '\0';
  httpd_query_key_value(rumpf, "pw", pwRoh, sizeof(pwRoh));
  urlDekodieren(pwRoh, pw, sizeof(pw));

  if (!passwortStimmt(pw)) {
    pwFehler = pwFehler + 1;
    if (pwFehler >= 5) {
      pwFehler = 0;
      pwSperreBis = millis() + 60000;
    }
    return textAntwort(req, "403 Forbidden", "Passwort falsch.");
  }
  pwFehler = 0;

  if (!alarmVerbunden()) {
    return textAntwort(req, "503 Service Unavailable",
                       "Die Alarmanlage antwortet nicht - Kabel zwischen den Boards pruefen.");
  }

  /* Nur ein Merker wird gesetzt. Gesendet wird in loop(), damit der
     Webserver-Task nicht auf die serielle Schnittstelle zugreift, die
     ebenfalls von loop() bedient wird. So braucht es keine Sperre.         */
  freigabeAnfordern = true;
  klingelAktiv = false;
  return textAntwort(req, "200 OK", "Freigegeben - die Tür kann jetzt durchschritten werden.");
}

// Einzelbild, zum Beispiel fuer den Schnappschuss-Knopf
static esp_err_t bildHandler(httpd_req_t *req) {
  camera_fb_t *fb = esp_camera_fb_get();
  if (!fb) {
    httpd_resp_send_500(req);
    return ESP_FAIL;
  }
  httpd_resp_set_type(req, "image/jpeg");
  httpd_resp_set_hdr(req, "Content-Disposition", "inline; filename=kamera.jpg");
  httpd_resp_set_hdr(req, "Cache-Control", "no-store");
  esp_err_t res = httpd_resp_send(req, (const char *)fb->buf, fb->len);
  esp_camera_fb_return(fb);           // Puffer zwingend zurueckgeben
  return res;
}

/* ---------------------------------------------------------------------------
   LIVEBILD ALS MJPEG

   Motion JPEG ueber HTTP ist kein echtes Videoformat, sondern eine Folge
   einzelner JPEG-Bilder in einer nie endenden HTTP-Antwort. Der Inhaltstyp
   multipart/x-mixed-replace sagt dem Browser, dass jeder neue Teil den
   vorigen ersetzt. Jedes Bild wird durch eine Trennzeichenfolge eingeleitet
   und mit eigener Laengenangabe versehen.

       HTTP/1.1 200 OK
       Content-Type: multipart/x-mixed-replace;boundary=1234...

       --1234...
       Content-Type: image/jpeg
       Content-Length: 24731
       <24731 Bytes JPEG>
       --1234...
       Content-Type: image/jpeg
       ...

   Vorteile fuer dieses Projekt: jeder Browser kann es ohne Zusatzsoftware
   anzeigen, es genuegt ein <img>-Element, und der Mikrocontroller muss
   nichts kodieren - die Kamera liefert die JPEG-Bilder bereits fertig.
   Nachteil: jedes Bild wird vollstaendig uebertragen, es gibt keine
   Zwischenbildkompression wie bei H.264. Die Datenrate ist dadurch hoch,
   was bei hoher Aufloesung die Bildrate begrenzt.
   --------------------------------------------------------------------------- */

#define TEIL_GRENZE "123456789000000000000987654321"
static const char *STREAM_TYP = "multipart/x-mixed-replace;boundary=" TEIL_GRENZE;

/* Trenner und Kopfzeile sind zu einer Vorlage zusammengefasst. Dadurch geht
   pro Bild ein Schreibvorgang weniger an den Netzwerkstapel - bei 15 Bildern
   je Sekunde immerhin 15 TCP-Schreibzugriffe weniger pro Sekunde.          */
static const char *STREAM_KOPF =
    "\r\n--" TEIL_GRENZE "\r\n"
    "Content-Type: image/jpeg\r\n"
    "Content-Length: %u\r\n\r\n";

static esp_err_t streamHandler(httpd_req_t *req) {
  /* Jeder neue Stream erhaelt eine hoehere laufende Nummer, der alte sieht
     die Aenderung und beendet sich.

     Hintergrund: Der Handler laeuft in einer Schleife, die den Task des
     Webservers fuer die gesamte Dauer der Verbindung belegt. Laedt man die
     Seite neu, oeffnet der Browser eine zweite Verbindung, waehrend die
     erste noch haengt. Ohne diesen Mechanismus stapeln sich die Verbindungen,
     blockieren den einzigen Task des Servers und konkurrieren um dieselben
     Bildpuffer - die Kamera bleibt dann stehen. Genau dieser Fehler hat das
     System in einer fruehen Fassung regelmaessig aufgehaengt.              */
  uint32_t meine = streamGeneration + 1;
  streamGeneration = meine;

  esp_err_t res = httpd_resp_set_type(req, STREAM_TYP);
  if (res != ESP_OK) return res;
  httpd_resp_set_hdr(req, "Access-Control-Allow-Origin", "*");
  httpd_resp_set_hdr(req, "Cache-Control", "no-store");

  streamLaeuft = true;
  char     kopf[128];
  uint32_t bilder    = 0;
  int64_t  startZeit = esp_timer_get_time();

  while (streamGeneration == meine) {
    camera_fb_t *fb = esp_camera_fb_get();
    if (!fb) {
      /* Einzelne Fehlversuche sind im Betrieb normal. Erst eine laengere
         Serie deutet auf einen echten Defekt hin, etwa ein geloestes
         Flachbandkabel. Dann wird ein Neustart angefordert.                */
      kameraFehler = kameraFehler + 1;
      if (kameraFehler > 25) neustartAnfordern = true;
      vTaskDelay(pdMS_TO_TICKS(50));
      continue;
    }
    kameraFehler = 0;

    int kopfLaenge = snprintf(kopf, sizeof(kopf), STREAM_KOPF, (unsigned)fb->len);
    res = httpd_resp_send_chunk(req, kopf, kopfLaenge);
    if (res == ESP_OK) res = httpd_resp_send_chunk(req, (const char *)fb->buf, fb->len);
    esp_camera_fb_return(fb);

    if (res != ESP_OK) break;      // Browser hat die Seite geschlossen

    // Gleitende Bildratenmessung, einmal je Sekunde aktualisiert
    bilder++;
    int64_t jetzt = esp_timer_get_time();
    if (jetzt - startZeit >= 1000000) {
      fpsMal10  = (uint16_t)((bilder * 10000000ULL) / (uint64_t)(jetzt - startZeit));
      bilder    = 0;
      startZeit = jetzt;
    }

    /* Kurze Abgabe der Rechenzeit. Ohne sie bekaemen Tasks niedrigerer
       Prioritaet auf diesem Kern nie den Prozessor, und die Ueberwachung
       (Task Watchdog) wuerde den Task als haengend melden.                 */
    vTaskDelay(1);
  }

  streamLaeuft = false;
  fpsMal10 = 0;
  return res;
}

/* ---------------------------------------------------------------------------
   WEBSERVER STARTEN
   --------------------------------------------------------------------------- */

static void seiteAnmelden(httpd_handle_t server, const char *uri,
                          esp_err_t (*handler)(httpd_req_t *),
                          httpd_method_t methode = HTTP_GET) {
  httpd_uri_t eintrag = {};
  eintrag.uri      = uri;
  eintrag.method   = methode;
  eintrag.handler  = handler;
  eintrag.user_ctx = NULL;
  httpd_register_uri_handler(server, &eintrag);
}

/* Zwei getrennte Server auf zwei Ports und zwei Prozessorkernen.

   Der ESP32 hat zwei Kerne. Der Webserver bearbeitet Anfragen in genau
   einem Task je Serverinstanz - ein dauerhaft laufender Stream wuerde also
   jede weitere Anfrage an denselben Server blockieren. Deshalb:

       Port 80, Kern 0   Dashboard, Status, Steuerung   zusammen mit dem WLAN
       Port 81, Kern 1   ausschliesslich das Livebild

   Der WLAN-Stack des ESP32 laeuft fest auf Kern 0. Das Livebild bekommt mit
   Kern 1 den zweiten Kern weitgehend fuer sich, Bedienung und Bild bremsen
   sich dadurch gegenseitig kaum noch aus.                                  */
void serverStarten() {
  httpd_config_t config = HTTPD_DEFAULT_CONFIG();
  config.max_uri_handlers  = 12;
  config.lru_purge_enable  = true;   // aelteste Verbindung weichen lassen,
                                     // wenn alle Plaetze belegt sind
  config.stack_size        = 8192;   // Standard 4096 ist mit Kamera zu knapp
  /* Zeitueberschreitungen fuer Senden und Empfangen. Ohne sie kann ein
     abgestuerzter oder abgezogener Client eine Verbindung unbegrenzt
     offenhalten und den Server dauerhaft belegen.                          */
  config.recv_wait_timeout = 5;
  config.send_wait_timeout = 5;
  config.core_id           = 0;

  if (httpd_start(&webServer, &config) == ESP_OK) {
    seiteAnmelden(webServer, "/",              seiteHandler);
    seiteAnmelden(webServer, "/status",        statusHandler);
    seiteAnmelden(webServer, "/einstellungen", einstellungenHandler);
    seiteAnmelden(webServer, "/control",       controlHandler);
    seiteAnmelden(webServer, "/standard",      standardHandler);
    seiteAnmelden(webServer, "/freigeben",     freigebenHandler, HTTP_POST);
    seiteAnmelden(webServer, "/capture",       bildHandler);
  } else {
    Serial.println("Webserver (Port 80) konnte nicht starten");
  }

  config.server_port += 1;           // 81
  config.ctrl_port   += 1;           // interner Steuerport, muss eindeutig sein
  config.core_id      = 1;
  if (httpd_start(&streamServer, &config) == ESP_OK) {
    seiteAnmelden(streamServer, "/stream", streamHandler);
  } else {
    Serial.println("Stream-Server (Port 81) konnte nicht starten");
  }
}

/* ---------------------------------------------------------------------------
   KAMERA
   --------------------------------------------------------------------------- */

bool kameraStarten() {
  hatPsram = psramFound();

  camera_config_t config = {};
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
  config.pixel_format = PIXFORMAT_JPEG;   // Kompression macht der Sensor

  if (hatPsram) {
    /* Die Bildpuffer werden einmalig nach dieser Groesse angelegt. Darum
       wird bewusst mit der groesstmoeglichen Aufloesung initialisiert und
       gleich danach auf die Startaufloesung heruntergeschaltet: so passt
       spaeter jede waehlbare Groesse in die vorhandenen Puffer und beim
       Umschalten muss nie Speicher nachgefordert werden. Genau daran
       scheitern viele ESP32-CAM-Projekte im laufenden Betrieb.             */
    config.frame_size   = FRAMESIZE_UXGA;
    config.jpeg_quality = START_QUALITAET;
    /* Zwei Puffer im Wechsel (double buffering): waehrend einer uebertragen
       wird, fuellt die Kamera bereits den anderen.                         */
    config.fb_count     = 2;
    config.fb_location  = CAMERA_FB_IN_PSRAM;
    /* Immer das neueste Bild ausliefern statt der Reihe nach abzuarbeiten.
       Verhindert, dass sich bei langsamer Verbindung ein Rueckstau alter
       Bilder bildet und das Livebild der Wirklichkeit hinterherlaeuft.     */
    config.grab_mode    = CAMERA_GRAB_LATEST;
  } else {
    // Notbetrieb ohne PSRAM: kleiner Puffer im internen RAM
    config.frame_size   = FRAMESIZE_SVGA;
    config.jpeg_quality = 18;
    config.fb_count     = 1;
    config.fb_location  = CAMERA_FB_IN_DRAM;
    config.grab_mode    = CAMERA_GRAB_WHEN_EMPTY;
  }

  esp_err_t err = esp_camera_init(&config);
  if (err != ESP_OK) {
    Serial.printf("Kamera-Fehler 0x%x - Flachbandkabel der Kamera pruefen\n", err);
    return false;
  }

  sensor_t *s = esp_camera_sensor_get();
  if (s) {
    framesize_t start = START_GROESSE;
    if (start > maxGroesse()) start = maxGroesse();
    s->set_framesize(s, start);
    s->set_quality(s, START_QUALITAET);
  }

  if (!hatPsram) {
    Serial.println("WARNUNG: Kein PSRAM gefunden - hoechstens 800x600 moeglich.");
    Serial.println("         In der IDE unter Werkzeuge PSRAM auf \"Enabled\" stellen.");
  }
  return true;
}

/* ---------------------------------------------------------------------------
   VERBINDUNG ZUM HAUPTKNOTEN
   --------------------------------------------------------------------------- */

void linkZeileAuswerten() {
  if (linkPuffer[0] == 'Z' && linkPuffer[1] == ':') {
    int z = atoi(linkPuffer + 2);
    if (z >= 0 && z <= 2) {
      /* Flankenerkennung: gemeldet wird nur der Wechsel nach ALARM, nicht
         jedes Lebenszeichen waehrend des Alarms - sonst kaeme alle zwei
         Sekunden eine neue Meldung aufs Handy.                             */
      if (z == 2 && anlagenZustand != 2) {
        Serial.println("Hauptknoten meldet ALARM");
        pushAusloesen(PUSH_ALARM);
      }
      anlagenZustand = (uint8_t)z;
      letzteMeldung  = millis();     // zugleich das Lebenszeichen
    }
  }
}

void linkBedienen() {
  while (alarmLink.available()) {
    char c = alarmLink.read();
    if (c == '\n') {
      linkPuffer[linkLaenge] = 0;
      if (linkLaenge) linkZeileAuswerten();
      linkLaenge = 0;
    } else if (c != '\r' && linkLaenge < sizeof(linkPuffer) - 1) {
      linkPuffer[linkLaenge++] = c;
    }
  }
}

/* ---------------------------------------------------------------------------
   SETUP
   --------------------------------------------------------------------------- */

void setup() {
  Serial.begin(115200);
  delay(300);
  Serial.println("\n\nAlarmanlage Kameraknoten startet");

  pinMode(PIN_KLINGEL, INPUT_PULLUP);
  alarmLink.begin(9600, SERIAL_8N1, PIN_LINK_RX, PIN_LINK_TX);

  if (!kameraStarten()) {
    Serial.println("Neustart in 5 s");
    delay(5000);
    ESP.restart();
  }
  Serial.println("Kamera laeuft");

  /* Blitz-LED an einen PWM-Kanal binden. Die Helligkeit ergibt sich aus dem
     Tastverhaeltnis: bei 5 kHz Grundfrequenz und 8 Bit Aufloesung sind 256
     Stufen einstellbar, fuer das Auge flimmerfrei.                         */
  ledcAttach(PIN_BLITZ, 5000, 8);
  ledcWrite(PIN_BLITZ, 0);

  WiFi.setHostname("alarmanlage-cam");
  WiFi.mode(WIFI_STA);               // nur Teilnehmer, kein eigener Hotspot
  /* Stromsparen abschalten. Im Sparmodus schaltet der Funkteil zwischen den
     Empfangsfenstern ab, was Antwortzeiten im dreistelligen Millisekunden-
     bereich erzeugt - fuer ein Livebild unbrauchbar.                       */
  WiFi.setSleep(false);
  WiFi.setAutoReconnect(true);
  WiFi.begin(WLAN_SSID, WLAN_PASSWORT);

  Serial.print("Verbinde mit WLAN ");
  Serial.print(WLAN_SSID);
  unsigned long start = millis();
  while (WiFi.status() != WL_CONNECTED && millis() - start < 20000) {
    delay(500);
    Serial.print(".");
  }
  Serial.println();
  if (WiFi.status() != WL_CONNECTED) {
    Serial.println("Noch kein WLAN - versuche es im Hintergrund weiter.");
    Serial.println("Stimmen WLAN_SSID und WLAN_PASSWORT? (nur 2,4-GHz-Netze)");
  }

  serverStarten();
  pushStarten();
}

/* ---------------------------------------------------------------------------
   HAUPTSCHLEIFE

   Die eigentliche Arbeit erledigen die beiden Webserver-Tasks im Hintergrund.
   loop() ist nur fuer die Dinge zustaendig, die nicht aus einem Webserver-
   Task heraus passieren sollen: serielle Kommunikation, Klingelknopf,
   Netzueberwachung und Diagnose. Push-Meldungen stoesst loop() nur an,
   gesendet werden sie im Push-Task.
   --------------------------------------------------------------------------- */

void loop() {
  unsigned long jetzt = millis();

  linkBedienen();

  // Vom Dashboard angeforderte Freigabe an den Hauptknoten weitergeben
  if (freigabeAnfordern) {
    freigabeAnfordern = false;
    alarmLink.println("FREI");
    Serial.println("Freigabe an die Alarmanlage gesendet");
  }

  /* Klingelknopf, Flankenauswertung mit Entprellung.
     Zwei Sekunden Sperre nach dem Druck verhindern, dass mehrfaches
     Antippen eine Flut von Meldungen erzeugt.                              */
  static bool          klingelVorher      = false;
  static unsigned long klingelSperre      = 0;
  static bool          schonGepusht       = false;
  static unsigned long letzterKlingelPush = 0;
  bool gedrueckt = digitalRead(PIN_KLINGEL) == LOW;
  if (gedrueckt && !klingelVorher && jetzt - klingelSperre > 2000) {
    klingelSperre = jetzt;
    klingelAktiv  = true;
    klingelZeit   = jetzt;
    alarmLink.println("KLINGEL");
    Serial.println("Es hat geklingelt");

    /* Aufs Handy hoechstens einmal je PUSH_KLINGEL_PAUSE_MS. Wer ungeduldig
       mehrmals klingelt, loest am Hauptknoten jedes Mal den Ton aus, aber
       nicht jedes Mal eine Meldung mit Foto.                               */
    if (!schonGepusht || jetzt - letzterKlingelPush >= PUSH_KLINGEL_PAUSE_MS) {
      schonGepusht       = true;
      letzterKlingelPush = jetzt;
      pushAusloesen(PUSH_KLINGEL);
    }
  }
  klingelVorher = gedrueckt;

  /* Abriss der Verbindung zum Hauptknoten einmal melden. warVerbunden
     verhindert eine Meldung direkt nach dem Start, solange sich der
     Hauptknoten noch gar nicht gemeldet hat.                               */
  static bool warVerbunden = false;
  bool verbundenJetzt = alarmVerbunden();
  if (warVerbunden && !verbundenJetzt) {
    Serial.println("Hauptknoten antwortet nicht mehr");
    pushAusloesen(PUSH_VERBINDUNG);
  }
  warVerbunden = verbundenJetzt;

  if (klingelAktiv && jetzt - klingelZeit > KLINGEL_ANZEIGE_MS) {
    klingelAktiv = false;
  }

  /* WLAN ueberwachen und Adresse bekannt geben.
     Der Name im lokalen Netz wird ueber mDNS angemeldet, dadurch ist das
     Dashboard auch ohne Kenntnis der IP-Adresse unter alarmanlage.local
     erreichbar. Zusaetzlich bekommt der Hauptknoten die Adresse alle zehn
     Sekunden gemeldet und gibt sie in seinem seriellen Monitor aus.        */
  static bool          mdnsLaeuft      = false;
  static unsigned long letzteIpMeldung = 0;
  static unsigned long wlanWegSeit     = 0;

  if (WiFi.status() == WL_CONNECTED) {
    wlanWegSeit = 0;
    if (!mdnsLaeuft) {
      mdnsLaeuft = MDNS.begin(MDNS_NAME);
      if (mdnsLaeuft) MDNS.addService("http", "tcp", 80);
      Serial.print("Dashboard: http://");
      Serial.print(WiFi.localIP());
      Serial.printf("   oder   http://%s.local\n", MDNS_NAME);
    }
    if (jetzt - letzteIpMeldung >= 10000) {
      letzteIpMeldung = jetzt;
      alarmLink.print("IP:");
      alarmLink.println(WiFi.localIP());
    }
  } else {
    /* Selbstueberwachung: bleibt das WLAN laenger weg, als die automatische
       Wiederverbindung braucht, startet sich der Knoten neu. Das faengt
       Zustaende ab, aus denen sich der Netzwerkstapel nicht mehr von selbst
       erholt. Fuer ein Geraet, das unbeaufsichtigt laeuft, ist ein
       definierter Neustart besser als ein stiller Ausfall.                 */
    if (wlanWegSeit == 0) {
      wlanWegSeit = jetzt;
      Serial.println("WLAN verloren");
    } else if (jetzt - wlanWegSeit > WLAN_NEUSTART_MS) {
      Serial.println("WLAN kommt nicht zurueck - Neustart");
      delay(100);
      ESP.restart();
    }
  }

  // Dasselbe fuer die Kamera, angefordert aus dem Stream-Task
  if (neustartAnfordern) {
    Serial.println("Kamera antwortet nicht mehr - Neustart");
    delay(100);
    ESP.restart();
  }

  /* Diagnosezeile alle zehn Sekunden.
     Fuer die Fehlersuche die wichtigste Ausgabe: ein stetig fallender
     freier Speicher deutet auf ein Speicherleck hin, ein RSSI schlechter
     als -70 dBm erklaert Ruckler, und "anlage weg" zeigt sofort, dass die
     Verbindung zum Hauptknoten unterbrochen ist.                           */
  static unsigned long letzteDiagnose = 0;
  if (jetzt - letzteDiagnose >= 10000) {
    letzteDiagnose = jetzt;
    sensor_t *s = esp_camera_sensor_get();
    Serial.printf("%s | %.1f fps | heap %u B | psram %u B | stream %s | rssi %d dBm | anlage %s\n",
                  s ? groesseText(s->status.framesize) : "?",
                  fpsMal10 / 10.0,
                  (unsigned)ESP.getFreeHeap(),
                  (unsigned)ESP.getFreePsram(),
                  streamLaeuft ? "an" : "aus",
                  (int)WiFi.RSSI(),
                  alarmVerbunden() ? "verbunden" : "weg");
  }

  delay(5);
}
