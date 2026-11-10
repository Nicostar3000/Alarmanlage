/* ===========================================================================
   ALARMANLAGE - ZUGANGSDATEN DES KAMERAKNOTENS
   Gehoert zu kameraknoten.ino und liegt im selben Ordner.
   ---------------------------------------------------------------------------

   Alle Geheimnisse stehen an genau einer Stelle. Das ist ein bewaehrtes
   Prinzip: Wer das Programm weitergibt oder veroeffentlicht, muss nur diese
   eine Datei durch Platzhalter ersetzen und vergisst nichts.

   Das Repository ist privat, deshalb liegt diese Datei mit auf GitHub.
   Vor einer Abgabe oder Veroeffentlichung: Werte ersetzen. Stand die Datei
   schon einmal in einem oeffentlichen Repository, stehen die Werte fuer
   immer im Git-Verlauf - dann WLAN-Passwort, Dashboard-Passwort und
   ntfy-Thema aendern.
   =========================================================================== */

// WLAN. Der ESP32 funkt nur im 2,4-GHz-Band, ein reines 5-GHz-Netz findet er nicht.
const char* WLAN_SSID     = "DEIN_WLAN";
const char* WLAN_PASSWORT = "DEIN_WLAN_PASSWORT";

// Passwort fuers Freischalten und Einstellen im Dashboard - lang waehlen,
// nicht "geheim" lassen (das Dashboard warnt sonst)
const char* DASHBOARD_PW  = "geheim";

/* Push-Meldungen ueber ntfy. Dieses Thema in der ntfy-App abonnieren.
   Leer lassen ("") schaltet die Meldungen ab. Der Name ist das einzige
   Geheimnis - wer ihn kennt, liest mit. Deshalb lang und zufaellig.        */
const char* NTFY_THEMA = "alarmanlage-EIGENES-THEMA";
