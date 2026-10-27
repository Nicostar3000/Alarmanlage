// Zugangsdaten fuer kameraknoten.ino.
//
// Das Repo ist privat, deshalb liegt diese Datei mit auf GitHub. Soll das
// Repo einmal oeffentlich werden: Datei vorher aus dem Repo nehmen und
// WLAN-Passwort, Dashboard-Passwort und Telegram-Token aendern - sie stehen
// sonst fuer immer im Git-Verlauf.

const char* WLAN_SSID     = "DEIN_WLAN";
const char* WLAN_PASSWORT = "DEIN_WLAN_PASSWORT";
const char* DASHBOARD_PW  = "geheim";   // Passwort fuers Freischalten - lang waehlen, nicht "geheim" lassen

// Push-Meldungen ueber Telegram. Leer lassen = aus.
// Einrichtung: Projektdokumentation, Abschnitt 7.
const char* TELEGRAM_TOKEN = "";   // vom @BotFather, z. B. "123456789:AAH..."
const char* TELEGRAM_CHAT  = "";   // Chat-ID, z. B. "123456789" - bei einer Gruppe negativ, z. B. "-1001234567890"
