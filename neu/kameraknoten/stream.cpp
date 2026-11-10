// Live-Bild als MJPEG-Stream auf Port 81 - gehoert zu kameraknoten.ino.
//
// Laeuft auf einem eigenen kleinen Webserver (esp_http_server) mit eigenem
// Task. Der normale Webserver auf Port 80 bleibt so frei fuer Zustand und
// Freigabe, auch waehrend ein Browser das Bild streamt. Eigene Datei wie im
// Espressif-Beispiel "CameraWebServer" - so kommen sich die Header von
// esp_http_server und WebServer.h nicht in die Quere.
//
// Es kann immer nur ein Browser gleichzeitig streamen. Weitere warten - das
// Dashboard merkt das und holt dann stattdessen laufend Einzelbilder.

#include <Arduino.h>
#include "esp_camera.h"
#include "esp_http_server.h"
#include "lwip/sockets.h"

camera_fb_t *bildHolen();   // in kameraknoten.ino

#define STREAM_GRENZE "alarmanlagebild"

static const char *STREAM_TYP = "multipart/x-mixed-replace;boundary=" STREAM_GRENZE;

// Hoechstens 20 Bilder pro Sekunde. Bei kleiner Aufloesung liefert die
// Kamera sonst so viele, dass WLAN und Prozessor dauernd voll ausgelastet
// sind - fluessiger sieht es dadurch nicht aus, es kostet nur Strom.
static const uint32_t STREAM_MIN_ABSTAND_MS = 50;

static httpd_handle_t streamServer = NULL;

static esp_err_t streamAnfrage(httpd_req_t *req) {
  esp_err_t res = httpd_resp_set_type(req, STREAM_TYP);
  if (res != ESP_OK) return res;
  httpd_resp_set_hdr(req, "Access-Control-Allow-Origin", "*");
  httpd_resp_set_hdr(req, "Cache-Control", "no-cache");

  // Nagle-Algorithmus aus: Mit ihm wartet jedes kleine Paket auf die
  // Bestaetigung des vorigen, und die schickt der Browser oft erst nach bis
  // zu 200 ms. Dann kommen gerade kleine Bilder nur stockend an, obwohl die
  // Kamera genug liefert.
  int an = 1;
  setsockopt(httpd_req_to_sockfd(req), IPPROTO_TCP, TCP_NODELAY, &an, sizeof(an));

  char     kopf[128];
  uint32_t letztesBild = 0;
  while (true) {
    uint32_t seit = millis() - letztesBild;
    if (seit < STREAM_MIN_ABSTAND_MS) vTaskDelay(pdMS_TO_TICKS(STREAM_MIN_ABSTAND_MS - seit));
    letztesBild = millis();

    camera_fb_t *fb = bildHolen();
    if (!fb) {
      res = ESP_FAIL;
      break;
    }
    // Trennlinie und Kopf in einem Stueck, dann das Bild - so wenig
    // einzelne Pakete wie moeglich
    int n = snprintf(kopf, sizeof(kopf),
                     "\r\n--" STREAM_GRENZE "\r\nContent-Type: image/jpeg\r\nContent-Length: %u\r\n\r\n",
                     (unsigned)fb->len);
    res = httpd_resp_send_chunk(req, kopf, n);
    if (res == ESP_OK) res = httpd_resp_send_chunk(req, (const char *)fb->buf, fb->len);
    esp_camera_fb_return(fb);
    if (res != ESP_OK) break;   // Browser hat die Seite geschlossen
  }
  return res;
}

void streamStarten() {
  httpd_config_t config = HTTPD_DEFAULT_CONFIG();
  config.server_port = 81;
  config.ctrl_port   = 32769;

  httpd_uri_t uri = {};
  uri.uri      = "/stream";
  uri.method   = HTTP_GET;
  uri.handler  = streamAnfrage;
  uri.user_ctx = NULL;

  if (httpd_start(&streamServer, &config) == ESP_OK) {
    httpd_register_uri_handler(streamServer, &uri);
    Serial.println("Live-Bild laeuft auf Port 81 (/stream)");
  } else {
    Serial.println("Live-Bild-Server startet nicht - Dashboard zeigt Einzelbilder");
  }
}
