# App (Android, Kotlin)

Schlüssel-App für das Fahrradschloss: koppelt das Handy, verbindet sich im Hintergrund, sobald das Schloss in Reichweite ist, sperrt und entsperrt, zeigt Zustand, Akku, Position und Alarm-Spuren und vibriert beim automatischen Entriegeln. Zustände, Ereignisse, Sicherheitsregeln und BLE-Vertrag stehen in `../CLAUDE.md` und gelten hier vollständig. Pfade in dieser Datei sind relativ zu `app/`.

## Befehle (im Ordner `app/`)
- Bauen: `./gradlew assembleDebug`
- Unit-Tests (JVM, ohne Gerät): `./gradlew testDebugUnitTest`
- Eine Testklasse: `./gradlew testDebugUnitTest --tests "*ProtocolCodecTest"`
- Lint: `./gradlew lintDebug`
- Installieren (Handy per USB/ADB): `./gradlew installDebug`
- Instrumentierte Tests (Gerät nötig): `./gradlew connectedDebugAndroidTest`

Nach jeder Änderung müssen Build, Unit-Tests und Lint durchlaufen. Die Verbindung zum Schloss lässt sich nur auf einem echten Handy mit echter Firmware testen, nicht im Emulator.

## Stack
- Kotlin, Coroutines und Flow
- Gradle mit Kotlin-DSL; Versionen zentral in `gradle/libs.versions.toml`
- Dieser Ordner ist das Gradle-Projekt; das Anwendungsmodul liegt im Unterordner `app/`
- UI-Toolkit, minSdk und Package-Name: siehe „Annahmen“

## Struktur (Pakete unter `app/src/main/java/<package>/`)
- `protocol/` – Kodierung und Dekodierung der BLE-Daten; reines Kotlin ohne Android-Abhängigkeit, getestet mit den Byte-Beispielen aus `../docs/ble-protocol.md`
- `ble/` – Kopplung, Verbindung, GATT-Operations-Queue
- `service/` – Hintergrundbetrieb (CompanionDeviceService, Foreground Service)
- `notify/` – Benachrichtigungen und Vibration
- `location/` – Position, Alarm-Spuren, GPX-Export
- `ui/` – Screens und ViewModels
- `data/` – Einstellungen und gekoppelte Geräte

## BLE
- Android verarbeitet pro Verbindung nur eine GATT-Operation zur Zeit. Alle Lese-, Schreib- und Notify-Operationen laufen über eine Queue, nie parallel.
- `BluetoothGattCallback` läuft nicht auf dem Main-Thread: Ergebnisse sofort an Coroutines/Flow übergeben.
- Verbindungsabbrüche sind der Normalfall (Besitzer geht weg). Fehler wie Status 133 abfangen, Wiederverbinden mit Backoff.
- Kopplung über den Companion Device Manager (`associate()` mit System-Dialog), danach Bonding mit Passkey-Eingabe.
- Berechtigungen ab Android 12: `BLUETOOTH_SCAN` mit `neverForLocation` und `BLUETOOTH_CONNECT`; dazu `POST_NOTIFICATIONS` für Benachrichtigungen.
- Über `APPROACH` entscheidet die Firmware. Die App schickt beim Verbinden keinen automatischen Entsperrbefehl.

## Hintergrundbetrieb
Automatisches Entriegeln funktioniert nur, wenn die App die Verbindung ohne Zutun aufbaut – auch bei geschlossener App und ausgeschaltetem Display.
- Präsenz über den Companion Device Manager: ab API 36 `startObservingDevicePresence(ObservingDevicePresenceRequest)` mit `CompanionDeviceService.onDevicePresenceEvent()`; auf älteren Versionen die in API 36 als veraltet markierte Variante `startObservingDevicePresence(String)` mit `onDeviceAppeared()`.
- Die aktive Verbindung hält ein Foreground Service vom Typ `connectedDevice` (Manifest-Berechtigung `FOREGROUND_SERVICE_CONNECTED_DEVICE`; die Typangabe ist ab Android 14 Pflicht).
- Die Zeit von „Schloss in Reichweite“ bis „authentifiziert verbunden“ messen und mit der Karenzzeit der Firmware abgleichen. Auf Geräten mit aggressivem Energiesparen (Hersteller-ROMs) gesondert prüfen.

## Sperren und Entsperren
- Buttons „Sperren“ und „Entsperren“. Lehnt die Firmware das Sperren ab (Rad bewegt sich), den Grund anzeigen.
- Meldet die Firmware `APPROACH`, zeigt die App eine Benachrichtigung mit Vibration. Aus dem Hintergrund vibriert Android nur für Benachrichtigungen, Klingeltöne und Alarme: deshalb einen Benachrichtigungskanal mit Vibrationsmuster nutzen, keinen direkten `Vibrator`-Aufruf. Kanaleinstellungen kann danach nur noch der Nutzer ändern; „Nicht stören“ kann die Vibration unterdrücken.
- Vorschlag: Aktion „Wieder sperren“ direkt in der Benachrichtigung, damit sich ein unerwartetes Entriegeln sofort rückgängig machen lässt.
- Einstellungen: Auto-Wiederverriegeln ein/aus und Zeit. Die Werte liegen im Gerät; die App liest sie beim Verbinden und schreibt Änderungen über die Konfigurations-Characteristic. Den Wertebereich gibt die Firmware vor.

## Position und Spur
- Solange verbunden: aktuelle Position mit Zeit und Fix-Qualität anzeigen. Die letzte Position lokal speichern und ohne Verbindung als „zuletzt bekannt“ zeigen.
- Karte: Koordinaten plus Button, der die Position per `geo:`-Intent in der Karten-App öffnet. Eine eingebettete Karte wäre eine neue Abhängigkeit, also nur nach Rückfrage.
- Alarm-Spur: beim Verbinden automatisch abholen, Empfang bestätigen, lokal als Datei speichern und per Benachrichtigung melden. Anzeige als Liste mit Zeiten, Export als GPX über das Teilen-Menü. Spuren und Alarme erfährt die App erst bei der nächsten Verbindung.
- Keine Standortberechtigung nötig: Die Positionen kommen vom Schloss, nicht vom Handy-GPS.
- Positionsdaten bleiben auf dem Handy; kein Upload.

## Sicherheit
- Passkeys, Schlüssel und Bond-Infos nie loggen.
- Wird ein App-eigener Schlüssel nötig: im Android Keystore ablegen, nie im Klartext in Preferences.

## Annahmen (vor dem Festschreiben bestätigen lassen)
- UI mit Jetpack Compose
- minSdk 31 (Android 12, neues Bluetooth-Berechtigungsmodell)
- Package-Name: offen

## Referenzen
- Companion Device Manager: https://developer.android.com/develop/connectivity/bluetooth/companion-device-pairing
- Foreground-Service-Typen: https://developer.android.com/develop/background-work/services/fgs/service-types
- Bluetooth-Berechtigungen: https://developer.android.com/develop/connectivity/bluetooth/bt-permissions
- Vibration (Haptics-APIs): https://developer.android.com/develop/ui/views/haptics/haptics-apis
