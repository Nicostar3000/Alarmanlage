// Zugangsdaten fuer kameraknoten.ino.
//
// Das Repo ist privat, deshalb liegt diese Datei mit auf GitHub. Soll das
// Repo einmal oeffentlich werden: Datei vorher aus dem Repo nehmen und
// WLAN-Passwort, Dashboard-Passwort und ntfy-Thema aendern - sie stehen
// sonst fuer immer im Git-Verlauf.

const char* WLAN_SSID     = "DEIN_WLAN";
const char* WLAN_PASSWORT = "DEIN_WLAN_PASSWORT";
const char* DASHBOARD_PW  = "geheim";   // Passwort fuers Freischalten - lang waehlen, nicht "geheim" lassen

// Push-Meldungen. Leer lassen = aus. Beide Dienste gleichzeitig gehen auch.
// Dieses Thema in der ntfy-App abonnieren - wer den Namen kennt, liest mit.
const char* NTFY_THEMA     = "alarmanlage-EIGENES-THEMA";
const char* TELEGRAM_TOKEN = "";   // vom @BotFather, z. B. "123456789:AAH..."
const char* TELEGRAM_CHAT  = "";   // eigene Chat-ID, z. B. "123456789"
