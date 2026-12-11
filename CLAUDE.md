# Fahrradschloss

Elektronisches Fahrradschloss mit Bewegungsalarm. Ein ESP32-C5 am Rad erkennt Bewegung (IMU und GPS), steuert Sirene und Schloss-Aktor und entriegelt, wenn sich das gekoppelte Handy nähert. Die Android-App auf dem Handy ist der Schlüssel.

## Repo
- `firmware/` – ESP32-C5 mit PlatformIO und Arduino-Core. Befehle und Regeln: `firmware/CLAUDE.md`
- `app/` – Android-App in Kotlin. Befehle und Regeln: `app/CLAUDE.md`
- `docs/ble-protocol.md` – BLE-Schnittstelle, der Vertrag zwischen Firmware und App
- `docs/hardware.md` – Pinbelegung, Schaltung, gemessene Ströme

Auf Root-Ebene gibt es keinen Build. Vor Build- oder Testläufen die CLAUDE.md des Teilprojekts lesen. Fehlt eine Datei unter `docs/`, sie vor der ersten Implementierung anlegen und mit dem Nutzer abstimmen.

## Festgelegtes Verhalten
- Nähert sich das gekoppelte Handy, entriegelt das Schloss automatisch, der Alarm geht aus und das Handy vibriert.
- In der App lässt sich das Rad sperren: Aktor verriegelt, Alarm scharf – auch wenn das Handy verbunden bleibt.
- Reißt die Verbindung ab, wird der Alarm scharf. Bewegung löst dann Alarm aus.
- Optional, in der App ein- und ausschaltbar mit einstellbarer Zeit: Wird das Rad nach einem automatischen Entriegeln so lange nicht bewegt, verriegelt es wieder und der Alarm wird scharf.
- Bewegung erkennen IMU und GPS.
- GPS-Position: Solange das Handy verbunden ist, zeigt die App die aktuelle Position, danach die zuletzt bekannte. Ab einem Bewegungsalarm zeichnet das Gerät eine GPS-Spur auf und überträgt sie zusammen mit dem Alarmereignis (Zeit, Auslöser) bei der nächsten Verbindung.
- Kein Deep Sleep: Der ESP bleibt ständig per BLE erreichbar.
- Alarm nur lokal (Sirene/Piezo). Es gibt kein Mobilfunk- oder LoRa-Modul: Position und Alarme erreichen die App nur über BLE.

## Zustände und Ereignisse
Gemeinsame Begriffe für Firmware, Protokoll und App.

- Alarm: `DISARMED`, `ARMING` (Verbindung weg, Übergang läuft; Bedingung offen), `ARMED`, `PRE_ALARM` (Bewegung erkannt, Karenzzeit läuft), `ALARM` (Sirene, zeitlich begrenzt)
- Schloss: `UNLOCKED`, `LOCKED`, `MOVING`, `UNKNOWN`

| Ereignis | Wirkung |
|---|---|
| `APPROACH` | Aktor öffnet (falls verriegelt), Alarm `DISARMED`, App vibriert |
| `APP_LOCK` | nur bei Stillstand: Aktor verriegelt, Alarm `ARMED` |
| `APP_UNLOCK` | Aktor öffnet, Alarm `DISARMED` |
| `AUTO_RELOCK` | nur wenn aktiviert und `APPROACH` den Aktor geöffnet hat: Nach `AUTO_RELOCK_S` Stillstand verriegelt der Aktor, Alarm `ARMED` (wie `APP_LOCK`) |
| `LINK_LOST` | Alarm über `ARMING` nach `ARMED`; der Aktor bleibt, wie er ist |
| `MOTION_IMU`, `MOTION_GPS` | in `ARMED`: `PRE_ALARM`; kommt in der Karenzzeit kein `APPROACH` oder `APP_UNLOCK`: `ALARM` |

`PRE_ALARM` gibt einer laufenden Wiederverbindung Zeit: Die App verbindet im Hintergrund nicht sofort, und ohne Karenzzeit löst der Besitzer beim Zurückkommen selbst Alarm aus.

## Sicherheitsregeln
Personenschutz:
- Der Aktor verriegelt nur bei bestätigtem Stillstand, ausgelöst durch `APP_LOCK` oder `AUTO_RELOCK`. Ein Sperrbefehl während Bewegung wird abgelehnt. Setzt während des Verriegelns Bewegung ein, bricht der Aktor ab und öffnet wieder.
- Ein Reset oder Brownout während einer Aktorbewegung darf nicht zum Verriegeln führen. Nach jedem Neustart den Schlosszustand neu bestimmen, im Zweifel `UNKNOWN`.

Diebstahlschutz:
- Als „Handy in der Nähe“ zählt nur eine bestehende, verschlüsselte, gebondete BLE-Verbindung (LE Secure Connections mit MITM-Schutz). MAC-Adresse, Gerätename oder RSSI allein lassen sich fälschen oder manipulieren und berechtigen nie.
- `APPROACH` verlangt alles zusammen: authentifizierte Verbindung, vorherige Abwesenheit von mindestens `ABSENCE_MIN` (kurze Verbindungsabbrüche zählen nicht) und gemittelte RSSI über der kalibrierten Schwelle. Bestand die Verbindung seit `APP_LOCK` ohne Unterbrechung, gibt es kein `APPROACH`. Nach einem Neustart erst wieder nach einer vollständigen Abwesenheit.
- Über `APPROACH` entscheidet die Firmware; die App schickt dafür keinen eigenen Entsperrbefehl.
- Befehle (Sperren, Entsperren, Konfiguration, Kopplung) nur über Characteristics, die Verschlüsselung und Authentifizierung verlangen.
- Neue Handys nur koppeln, wenn noch kein Bond existiert oder ein bereits gekoppeltes Handy die Kopplung freigibt.
- Keine Passkeys, Schlüssel oder Bond-Daten in Repo, Logs oder Testdaten.
- Positionsdaten bleiben auf Schloss und Handy: kein Upload, keine Cloud-Dienste ohne Rückfrage.
- Bekanntes Restrisiko: Ein Relay-Angriff (Funkstrecke zum Handy künstlich verlängert) löst `APPROACH` aus und öffnet das Schloss. Der ESP32-C5 kann kein Channel Sounding (sichere Abstandsmessung). Die Vibration dient deshalb auch als Warnsignal. Nicht als gelöst darstellen.

## BLE-Schnittstelle
- UUIDs, Datenformate und Befehle stehen nur in `docs/ble-protocol.md`; der Code übernimmt sie von dort.
- Protokolländerungen in einem Commit: Spezifikation, Firmware und App. Protokollversion (eigene Characteristic) erhöhen; die App meldet inkompatible Versionen verständlich.
- Byte-Beispiele aus der Spezifikation sind Testfälle auf beiden Seiten.
- Einstellungen, die das Gerät auch ohne Handy durchsetzen muss (z. B. `AUTO_RELOCK`), liegen im Gerät (NVS). Die App liest und schreibt sie über eine authentifizierte Konfigurations-Characteristic; den Wertebereich prüft die Firmware.
- Große Datenmengen (GPS-Spur) in Blöcken mit Sequenznummer und Prüfsumme; die Übertragung ist fortsetzbar, und das Gerät löscht erst nach Bestätigung durch die App.
- Mehrbyte-Werte Little Endian, Zeitangaben in UTC.

## Arbeitsweise
- Doku und Kommentare auf Deutsch, Bezeichner (Variablen, Funktionen, Dateien) auf Englisch.
- Fehlende Hardware-Angaben (Pins, Modelle, Grenzwerte) erfragen statt annehmen.
- Neue Abhängigkeiten (Libraries, Gradle-Plugins) nur nach Rückfrage.
- Was nur mit echter Hardware prüfbar ist (Flashen, BLE mit dem Handy, RSSI, Stromaufnahme), nicht als erledigt melden, sondern eine kurze Prüfanleitung für den Nutzer schreiben.
- Nicht committen: `.pio/`, `local.properties`, Keystores (`*.jks`, `*.keystore`), `CLAUDE.local.md`.

## Offene Entscheidungen
Nicht eigenmächtig festlegen, vor der Umsetzung nachfragen.
- `APPROACH` zusätzlich nur bei entsperrtem Handy (erschwert Relay-Angriffe, kostet Komfort)?
- Scharfschalten nach Verbindungsverlust sofort oder erst nach Stillstand?
- Notöffnung ohne Handy (Akku leer, Handy verloren)?
- Warnton zu Beginn von `PRE_ALARM`?
- Hardware: Board, GPS-Modell, Aktor-Typ, Endlagensensor, Akku (Typ, Kapazität, Laden).
