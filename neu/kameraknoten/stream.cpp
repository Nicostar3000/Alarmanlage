/* ===========================================================================
   ALARMANLAGE - KAMERAKNOTEN, LIVEBILD
   Gehoert zu kameraknoten.ino und liegt im selben Ordner.
   ---------------------------------------------------------------------------

   WARUM EINE EIGENE DATEI UND EIN EIGENER SERVER

   Das Livebild laeuft auf einem eigenen kleinen Webserver (esp_http_server
   aus dem ESP-IDF) auf Port 81 mit eigenem FreeRTOS-Task. Ein Stream haelt
   seine Verbindung dauerhaft offen - liefe er beim Dashboard auf Port 80
   mit, waere der Webserver dort blockiert, und Zustand und Freigabe
   reagierten nicht mehr. So bleiben beide unabhaengig.
   Die eigene Datei braucht es, weil sich die Header von esp_http_server und
   der Arduino-Bibliothek WebServer.h gegenseitig in die Quere kommen - so
   macht es auch das Espressif-Beispiel "CameraWebServer".

   Es kann immer nur ein Browser gleichzeitig streamen, denn der Server hat
   nur einen Task, und der steckt in der Schleife des laufenden Streams.
   Weitere Browser warten. Damit das Dashboard das erkennt, schickt es mit
   jedem Stream eine Kennung (?t=...), und dieser Server meldet ueber
   streamKennung, welcher Stream gerade laeuft, und ueber streamLetztesBild,
   wann er das letzte Bild verschickt hat. Kommt ein Browser nicht dran,
   holt er laufend Einzelbilder ueber Port 80; haengt sein Stream, verbindet
   er sich neu.

   Kern und Prioritaet: Der WLAN-Stack laeuft fest auf Kern 0, loop() mit
   dem Dashboard auf Kern 1 und ist dort meist untaetig. Der Stream-Task
   wird deshalb auf Kern 1 festgelegt - dort hat er fast den ganzen Kern
   fuer sich und konkurriert nicht mit dem WLAN-Treiber um Rechenzeit.

   ---------------------------------------------------------------------------
   LIVEBILD ALS MJPEG

   Motion JPEG ueber HTTP ist kein echtes Videoformat, sondern eine Folge
   einzelner JPEG-Bilder in einer nie endenden HTTP-Antwort. Der Inhaltstyp
   multipart/x-mixed-replace sagt dem Browser, dass jeder neue Teil den
   vorigen ersetzt. Jedes Bild wird durch eine Trennzeichenfolge eingeleitet
   und mit eigener Laengenangabe versehen:

       HTTP/1.1 200 OK
       Content-Type: multipart/x-mixed-replace;boundary=alarmanlagebild

       --alarmanlagebild
       Content-Type: image/jpeg
       Content-Length: 24731

       <24731 Bytes JPEG>
       --alarmanlagebild
       ...

   Vorteile fuer dieses Projekt: Jeder Browser kann es ohne Zusatzsoftware
   anzeigen, und der Mikrocontroller muss nichts kodieren - die Kamera
   liefert die JPEG-Bilder bereits fertig.
   Nachteil: Jedes Bild wird vollstaendig uebertragen, es gibt keine
   Zwischenbildkompression wie bei H.264. Die Datenrate ist dadurch hoch,
   was bei hoher Aufloesung die Bildrate begrenzt.
   Uebertragen wird mit Chunked Transfer Encoding: Die Gesamtlaenge der
   Antwort ist vorher nicht bekannt, also geht jedes Stueck mit eigener
   Laengenangabe raus (httpd_resp_send_chunk).
   =========================================================================== */

#include <Arduino.h>
#include "esp_camera.h"
#include "esp_http_server.h"
#include "lwip/sockets.h"

camera_fb_t *bildHolen();   // in kameraknoten.ino

/* Gemessene Bildrate in Zehntelbildern je Sekunde, fuer Dashboard und
   Diagnose. Ganzzahlig statt float: 16 Bit werden in einem Befehl
   geschrieben, ein anderer Task liest also nie einen halben Wert.          */
volatile uint16_t streamBilderMal10 = 0;

/* Fuer die Ueberwachung im Dashboard (siehe oben): Kennung des laufenden
   Streams (0 = keiner) und Zeitpunkt des zuletzt verschickten Bildes.      */
volatile uint32_t streamKennung     = 0;
volatile uint32_t streamLetztesBild = 0;

#define STREAM_GRENZE "alarmanlagebild"

static const char *STREAM_TYP = "multipart/x-mixed-replace;boundary=" STREAM_GRENZE;

/* Hoechstens 20 Bilder pro Sekunde. Bei kleiner Aufloesung liefert die
   Kamera sonst so viele, dass WLAN und Prozessor dauernd voll ausgelastet
   sind - fluessiger sieht es dadurch nicht aus (das Auge nimmt ab etwa
   16 Bildern je Sekunde eine fluessige Bewegung wahr), es kostet nur
   Strom und Waerme.                                                         */
static const uint32_t STREAM_MIN_ABSTAND_MS = 50;

static httpd_handle_t streamServer = NULL;

static esp_err_t streamAnfrage(httpd_req_t *req) {
  esp_err_t res = httpd_resp_set_type(req, STREAM_TYP);
  if (res != ESP_OK) return res;
  httpd_resp_set_hdr(req, "Access-Control-Allow-Origin", "*");   // Dashboard laeuft auf Port 80 = anderer Ursprung (CORS)
  httpd_resp_set_hdr(req, "Cache-Control", "no-cache");

  /* Nagle-Algorithmus aus (TCP_NODELAY). Er sammelt kleine Pakete und
     schickt das naechste erst, wenn das vorige bestaetigt ist. Der Browser
     bestaetigt aber oft verzoegert (Delayed ACK, bis zu 200 ms). Zusammen
     kommen dann gerade kleine Bilder nur stockend an, obwohl die Kamera
     genug liefert.                                                          */
  int an = 1;
  setsockopt(httpd_req_to_sockfd(req), IPPROTO_TCP, TCP_NODELAY, &an, sizeof(an));

  // Kennung aus der Adresse (?t=123), fehlt sie, gilt 1
  uint32_t kennung = 1;
  char query[32];
  char wert[12];
  if (httpd_req_get_url_query_str(req, query, sizeof(query)) == ESP_OK &&
      httpd_query_key_value(query, "t", wert, sizeof(wert)) == ESP_OK) {
    kennung = strtoul(wert, NULL, 10);
    if (kennung == 0) kennung = 1;
  }
  streamLetztesBild = millis();      // erst die Zeit, dann die Kennung - siehe handleStatus()
  streamKennung     = kennung;

  char     kopf[128];
  uint32_t letztesBild = 0;
  uint32_t bilder      = 0;
  uint32_t messStart   = millis();
  while (true) {
    // Bildrate begrenzen - vTaskDelay gibt die Rechenzeit an andere Tasks ab
    uint32_t seit = millis() - letztesBild;
    if (seit < STREAM_MIN_ABSTAND_MS) vTaskDelay(pdMS_TO_TICKS(STREAM_MIN_ABSTAND_MS - seit));
    letztesBild = millis();

    camera_fb_t *fb = bildHolen();
    if (!fb) {
      res = ESP_FAIL;
      break;
    }
    /* Trennlinie und Kopf in einem Stueck, dann das Bild - so wenig
       einzelne Schreibzugriffe auf den Netzwerkstapel wie moeglich.        */
    int n = snprintf(kopf, sizeof(kopf),
                     "\r\n--" STREAM_GRENZE "\r\nContent-Type: image/jpeg\r\nContent-Length: %u\r\n\r\n",
                     (unsigned)fb->len);
    res = httpd_resp_send_chunk(req, kopf, n);
    if (res == ESP_OK) res = httpd_resp_send_chunk(req, (const char *)fb->buf, fb->len);
    esp_camera_fb_return(fb);          // Puffer sofort zurueck an den Kameratreiber
    if (res != ESP_OK) break;          // Browser hat die Seite geschlossen oder haengt
    streamLetztesBild = millis();

    // Bildrate messen, einmal je Sekunde aktualisiert
    bilder++;
    uint32_t dauer = millis() - messStart;
    if (dauer >= 1000) {
      streamBilderMal10 = (uint16_t)(bilder * 10000UL / dauer);
      bilder    = 0;
      messStart = millis();
    }
  }
  streamKennung     = 0;
  streamBilderMal10 = 0;
  return res;
}

void streamStarten() {
  httpd_config_t config = HTTPD_DEFAULT_CONFIG();
  config.server_port = 81;
  config.ctrl_port   = 32769;          // interner Steuerport, muss je Serverinstanz eindeutig sein
  /* Zeitueberschreitungen fuer Senden und Empfangen in Sekunden. Ohne sie
     kann ein abgestuerzter oder abgezogener Browser die Verbindung
     unbegrenzt offenhalten und den Stream dauerhaft belegen.               */
  config.recv_wait_timeout = 5;
  config.send_wait_timeout = 5;
  config.core_id           = 1;        // Kern 1, siehe oben
  config.stack_size        = 8192;     // Standard 4096 ist mit Kamera knapp
  config.lru_purge_enable  = true;     // alte, haengende Verbindungen schliessen, wenn alle Plaetze belegt sind

  httpd_uri_t uri = {};
  uri.uri      = "/stream";
  uri.method   = HTTP_GET;
  uri.handler  = streamAnfrage;
  uri.user_ctx = NULL;

  if (httpd_start(&streamServer, &config) == ESP_OK) {
    httpd_register_uri_handler(streamServer, &uri);
    Serial.println("Livebild laeuft auf Port 81 (/stream)");
  } else {
    Serial.println("Livebild-Server startet nicht - Dashboard zeigt Einzelbilder");
  }
}
