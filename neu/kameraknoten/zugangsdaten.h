// Zugangsdaten fuer kameraknoten.ino.
//
// Das Repo ist privat, deshalb liegt diese Datei mit auf GitHub. Soll das
// Repo einmal oeffentlich werden: Datei vorher aus dem Repo nehmen und
// WLAN-Passwort, Dashboard-Passwort und ntfy-Thema aendern - sie stehen
// sonst fuer immer im Git-Verlauf.

const char* WLAN_SSID     = "GIG";
const char* WLAN_PASSWORT = "0w95Y30d";
const char* DASHBOARD_PW  = "geheim";   // Passwort fuers Freischalten - lang waehlen, nicht "geheim" lassen

// Push-Meldungen ueber ntfy. Leer lassen = aus.
// Dieses Thema in der ntfy-App abonnieren - wer den Namen kennt, liest mit.
// Einrichtung: Projektdokumentation, Abschnitt 7.
const char* NTFY_THEMA = "alarmanlage-j9ecsf6suiw7bf99";
