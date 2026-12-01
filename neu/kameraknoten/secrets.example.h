/* Zugangsdaten des Kameraknotens.

   Diese Datei ist die Vorlage. So geht's:
     1. Datei kopieren und die Kopie in  secrets.h  umbenennen
        (gleicher Ordner wie kameraknoten.ino)
     2. Werte unten eintragen
   secrets.h ist in .gitignore eingetragen und landet nie im Repository.  */

#pragma once

const char* WLAN_SSID     = "MEIN_WLAN";          // nur 2,4-GHz-Netze
const char* WLAN_PASSWORT = "MEIN_WLAN_PASSWORT";
const char* DASHBOARD_PW  = "LANGES_PASSWORT";    // Passwort fuers Freischalten

/* Push-Thema fuer die ntfy-App. Lang und zufaellig waehlen - wer den
   Namen kennt, liest mit. Leer lassen ("") schaltet Push-Meldungen ab.    */
const char* NTFY_THEMA    = "alarmanlage-BITTE-ZUFAELLIG-AENDERN";
