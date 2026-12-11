# Firmware (ESP32-C5)

PlatformIO-Projekt mit Arduino-Core 3.x. Zustände, Ereignisse, Sicherheitsregeln und BLE-Vertrag stehen in `../CLAUDE.md` und gelten hier vollständig. Pfade in dieser Datei sind relativ zu `firmware/`.

## Befehle (im Ordner `firmware/`)
- Bauen: `pio run -e esp32c5`
- Host-Tests ohne Hardware: `pio test -e native`
- Ein einzelner Test: `pio test -e native -f test_state_machine`
- Flashen (Board an USB nötig): `pio run -e esp32c5 -t upload`
- Serieller Monitor: `pio device monitor -e esp32c5`

Nach jeder Änderung müssen Build und Host-Tests durchlaufen.

## Toolchain
- Das offizielle PlatformIO-Paket für Espressif bietet keinen Arduino-Core 3.x und damit keinen ESP32-C5. Plattform ist deshalb der pioarduino-Fork, mit gepinnter Version:
  `platform = https://github.com/pioarduino/platform-espressif32/releases/download/<version>/platform-espressif32.zip`
- Environments: `esp32c5` (Zielhardware, `framework = arduino`) und `native` (Host-Tests, `test_framework = unity`).
- `board =` ist offen und hängt vom Entwicklungsboard ab.
- Bibliotheken: NimBLE-Arduino, Adafruit LSM6DS, Adafruit LIS3MDL (die Adafruit-Bibliotheken brauchen Adafruit BusIO und Adafruit Unified Sensor). Den GPS-Parser (NMEA oder u-blox UBX) erst nach der Wahl des GPS-Moduls festlegen.
- Abweichende sdkconfig-Optionen (z. B. für Light Sleep) über `custom_sdkconfig` in `platformio.ini` (pioarduino „Hybrid Compile“), nur nach Rückfrage.

## Struktur
- `include/pins.h` – einzige Stelle für Pinnummern
- `include/config.h` – Schwellwerte, Zeiten, Protokollversion; keine Zahlen direkt im Code
- `lib/lock_core/` – reine Logik ohne Arduino-Abhängigkeit: Zustandsautomat, `APPROACH`- und `AUTO_RELOCK`-Logik, Bewegungsklassifikation (IMU und GPS), Spur-Ringpuffer, Protokoll-Kodierung. Zeit, RSSI-Werte und Sensorereignisse werden hineingereicht.
- `src/` – Hardware und Verdrahtung: `ble/`, `sensors/` (IMU, GPS), `actuators/` (Schloss, Sirene), `power/` (Akku, Energiesparen), `storage/` (Einstellungen in NVS, Spur in LittleFS), `main.cpp`
- `test/test_*/` – Unity-Tests für `lib/lock_core/`; aufgezeichnete IMU-, GPS- und RSSI-Verläufe unter `test/data/`

PlatformIO baut `src/` für Tests nicht mit. Was getestet werden soll, gehört deshalb nach `lib/`.

## Hardware
| Teil | Anschluss | Hinweis |
|---|---|---|
| ESP32-C5 | – | BLE 5 (LE). WLAN bleibt aus und wird nicht initialisiert |
| Adafruit LSM6DSOX + LIS3MDL (#4517) | I2C (STEMMA QT); 0x6A Accel/Gyro, 0x1C Magnetometer | Interrupt-Pins INT1, INT2 (Accel/Gyro), INTM, DRDY (Magnetometer) |
| GPS-Empfänger | UART | Modell offen; läuft dauerhaft |
| Sirene/Piezo | GPIO über MOSFET | Typ offen |
| Schloss-Aktor | Treiberstufe | Servo oder Hubmagnet offen, Endlagensensor offen |
| Akku | ADC über Spannungsteiler | Typ und Kapazität offen |

Pins (ESP32-C5):
- IMU-INT1 an einen beliebigen interruptfähigen GPIO. Ohne Deep Sleep entfällt die Bindung an die LP-GPIOs; aus dem Light Sleep weckt jeder GPIO.
- GPIO1–GPIO6 sind zugleich die ADC1-Kanäle (Akkumessung).
- Strapping-Pins GPIO2, GPIO7, GPIO25, GPIO27, GPIO28 nicht für Signale nutzen, die beim Booten anliegen.
- Aktor und Sirene ziehen Stromspitzen: Versorgung puffern bzw. trennen, sonst Brownout-Reset.

## Energie
- Kein Deep Sleep (festgelegt). Ohne Verbindung sendet der ESP durchgehend Advertising; das Intervall steht in `config.h` (kürzer heißt schnellere Verbindung beim Herankommen, aber mehr Strom).
- Größte Dauerverbraucher sind der ESP mit BLE und das dauerhaft laufende GPS. Stromaufnahme je Zustand messen und in `../docs/hardware.md` festhalten; die Akku-Dimensionierung ist offen.
- Stromsparmodus des GPS-Moduls prüfen, sobald das Modell feststeht.
- Erlaubt ist nur Stromsparen, das BLE erhält: Modem-Sleep oder automatischer Light Sleep. Light Sleep braucht `CONFIG_PM_ENABLE` und `CONFIG_FREERTOS_USE_TICKLESS_IDLE` (ob die vorkompilierten Arduino-Bibliotheken das mitbringen, ist ungeprüft) und für BLE laut Espressif einen externen 32-kHz-Quarz. Im Light Sleep können außerdem GPS-Daten am UART verloren gehen. Erst messen, dann mit Rückfrage entscheiden.
- IMU: Beschleunigungssensor im Low-Power-Modus, Gyro und Magnetometer nur bei Bedarf. Bewegung per Wake-up-Interrupt an INT1 statt Polling (Register `WAKE_UP_THS`, `WAKE_UP_DUR`, `MD1_CFG`; Werte gegen das Datenblatt prüfen). Interrupt latched betreiben, Quelle nach jedem Ereignis lesen und quittieren; nach einem Reset die IMU komplett neu konfigurieren.

## Zustandsautomat und Alarm
- Der Automat aus `../CLAUDE.md` lebt vollständig in `lib/lock_core/` und ist per Host-Test abgedeckt, einschließlich des Verhaltens nach einem Reset.
- `APPROACH`-Erkennung mit Tests mindestens für: kurzer Verbindungsabbruch, Verbindung ohne vorherige Abwesenheit, RSSI unter der Schwelle, durchgehende Verbindung seit `APP_LOCK`, Neustart. `ABSENCE_MIN`, RSSI-Schwelle und Mittelungsfenster stehen in `config.h`; die RSSI-Schwelle mit dem echten Handy kalibrieren (Hosentasche und Hand).
- Karenzzeit in `PRE_ALARM` in `config.h` (Vorschlag: 10 s), an die gemessene Verbindungszeit der App anpassen.
- `AUTO_RELOCK`: Ein/aus und `AUTO_RELOCK_S` kommen aus der App und liegen in NVS (Standard: aus; Wertebereich in `config.h`, die Firmware prüft ihn). Der Timer startet nur, wenn `APPROACH` den Aktor geöffnet hat; jede Bewegung bricht ihn ab. Tests mindestens für: deaktiviert, Bewegung vor Ablauf, Ablauf bei Stillstand, `APPROACH` bei bereits offenem Aktor, Bewegung während des Verriegelns.
- Die IMU ist der schnelle Auslöser. `MOTION_GPS` nur bei gültigem Fix (Satellitenzahl, HDOP prüfen): Abstand zur Parkposition über einer Schwelle oder Geschwindigkeit über mehrere Fixes über einer Schwelle. Die Parkposition beim Scharfschalten merken. Ohne Fix (Keller, Garage) löst das GPS nichts aus.
- Ein einzelner Stoß (Wind, vorbeifahrender Lkw, jemand lehnt sich an) ist keine Bewegung. Kriterien konfigurierbar halten und mit aufgezeichneten Daten testen.
- Sirene pro Auslösung begrenzen; Dauer, Pause und Wiederholungen in `config.h`.

## GPS
- UART in einem eigenen Task fortlaufend lesen; RX-Puffer ausreichend groß, sonst gehen Sätze verloren.
- Bei gültigem Fix liefert das GPS auch die UTC-Zeit für Zeitstempel.
- Solange eine Verbindung besteht: aktuelle Position mit Fix-Qualität und Zeit per Notify an die App (Intervall in `config.h`).
- Spur: Aufzeichnung ab `PRE_ALARM` im Intervall aus `config.h` (Vorschlag: 10 s). Endet die Karenzzeit mit `APPROACH` oder `APP_UNLOCK`, wird sie verworfen. Zur Spur gehören Alarmzeit und Auslöser. Ringpuffer fester Größe; ist er voll, werden die ältesten Punkte überschrieben.
- Die Spur blockweise in LittleFS sichern, damit sie einen Reset übersteht (nicht pro Punkt schreiben). Die Partitionstabelle braucht dafür eine Datenpartition.
- Übertragung bei der nächsten authentifizierten Verbindung nach `../docs/ble-protocol.md`; löschen erst nach Bestätigung der App.

## Schloss-Aktor
- Die Stillstandsprüfung vor dem Verriegeln liegt in `lib/lock_core/` und hat eigene Tests. Aktor-Code darf sie nicht umgehen.
- Setzt während des Verriegelns Bewegung ein: abbrechen und wieder öffnen.
- Aktor nur mit Zeitlimit ansteuern, Blockieren erkennen, nicht dauerhaft bestromen. Hubmagnet mit Freilaufdiode.
- Schlosszustand nach jedem Neustart aus dem Endlagensensor lesen; ohne Sensor `UNKNOWN`. Nie aus dem letzten Befehl ableiten.
- Vor dem Verriegeln prüfen, ob die Akkureserve für das spätere Entriegeln reicht (Schwelle in `config.h`).

## BLE
- NimBLE-Arduino; der ESP ist Peripheral, die App verbindet sich.
- LE Secure Connections mit Bonding und MITM-Schutz über Passkey. Der Passkey steht nicht im Code (Bereitstellung offen). Ein fester Passkey ist nur zusammen mit dem eingeschränkten Kopplungsfenster aus `../CLAUDE.md` vertretbar.
- Bonds liegen in NVS und überstehen Neustarts.
- RSSI der bestehenden Verbindung regelmäßig lesen und an `lib/lock_core/` übergeben.
- BLE-Callbacks und ISRs kurz halten: Ereignis in eine FreeRTOS-Queue legen, Verarbeitung im Haupt-Task. Kein I2C und kein `delay()` in Callbacks oder ISRs.

## Stolperfallen
- Das Gerät läuft wochenlang durch: `millis()` läuft nach rund 49 Tagen über. Zeitdifferenzen immer als `now - start` mit vorzeichenlosen Typen rechnen oder das 64-Bit-`esp_timer_get_time()` nutzen.
- Keine dynamische Speicherbelegung in Dauerschleifen (Heap-Fragmentierung); Task-Watchdog aktiv lassen.
- NVS nur bei Zustandswechseln schreiben, LittleFS nur blockweise; nie pro Messwert (Flash-Verschleiß).
- Keine Passkeys oder Schlüssel loggen.

## Referenzen
- ESP32-C5 Sleep Modes: https://docs.espressif.com/projects/esp-idf/en/v5.5.5/esp32c5/api-reference/system/sleep_modes.html
- ESP-IDF Power Management (Light Sleep, Locks): https://docs.espressif.com/projects/esp-idf/en/release-v5.4/api-reference/system/power_management.html
- ESP32-C5 GPIO (Strapping-Pins, ADC): https://docs.espressif.com/projects/esp-idf/en/v5.5.5/esp32c5/api-reference/peripherals/gpio.html
- ESP32-C5 Datenblatt: https://www.espressif.com/sites/default/files/documentation/esp32-c5_datasheet_en.pdf
- IMU-Breakout: https://learn.adafruit.com/st-9-dof-combo
- LSM6DSOX (Datenblatt): https://st.com/en/product/lsm6dsox
- NimBLE-Arduino: https://github.com/h2zero/NimBLE-Arduino
- pioarduino: https://github.com/pioarduino/platform-espressif32
- PlatformIO, Code für Tests teilen: https://docs.platformio.org/en/latest/advanced/unit-testing/structure/shared-code.html
