/*
  test.ino – IMU-Test für das Fahrradschloss-Projekt

  Liest das Adafruit LSM6DSOX + LIS3MDL (9-DoF, Produkt #4517) über I2C aus
  und gibt die Messwerte als CSV über die serielle Schnittstelle aus.

  Voraussetzungen
  - Board-Paket "esp32" von Espressif, Version 3.x (mit ESP32-C5)
  - Bibliotheken über den Bibliotheksverwalter: "Adafruit LSM6DS" und
    "Adafruit LIS3MDL" (Adafruit BusIO und Adafruit Unified Sensor kommen als
    Abhängigkeiten mit)
  - Arduino IDE: Die Datei muss in einem Ordner namens "test" liegen.

  Ausgabe (115200 Baud)
  - Zeilen, die mit "#" beginnen, sind Statusmeldungen.
  - Danach eine CSV-Kopfzeile und ein Datensatz pro Intervall:
    t_ms, ax, ay, az [m/s^2], gx, gy, gz [deg/s], mx, my, mz [uT], temp_c [degC]
*/

#include <Arduino.h>
#include <Wire.h>
#include <Adafruit_LSM6DSOX.h>
#include <Adafruit_LIS3MDL.h>

// ---------------------------------------------------------------------------
// Einstellungen
// ---------------------------------------------------------------------------

// I2C-Pins: Standard des in der IDE gewählten Boards. Anders verdrahtet?
// Dann hier die GPIO-Nummern eintragen, z. B. const int I2C_SDA = 8;
const int I2C_SDA = SDA;
const int I2C_SCL = SCL;
const uint32_t I2C_FREQ_HZ = 400000;      // 400 kHz

const uint32_t SERIAL_BAUD = 115200;
const uint32_t OUTPUT_INTERVAL_MS = 250;  // 10 Hz; für mehr als ~50 Hz Baudrate erhöhen
const bool RUN_I2C_SCAN = true;           // Bus beim Start nach Geräten absuchen

// Mögliche I2C-Adressen: Standard zuerst, dann die per Lötbrücke umgestellte
const uint8_t IMU_ADDRESSES[] = {0x6A, 0x6B};  // LSM6DSOX (Beschleunigung, Drehrate)
const uint8_t MAG_ADDRESSES[] = {0x1C, 0x1E};  // LIS3MDL (Magnetfeld)

// ---------------------------------------------------------------------------

Adafruit_LSM6DSOX imu;
Adafruit_LIS3MDL mag;

bool imuReady = false;
bool magReady = false;
uint32_t lastOutputMs = 0;

// Prüft, ob unter der Adresse ein Gerät antwortet.
bool i2cDevicePresent(uint8_t address) {
  Wire.beginTransmission(address);
  return Wire.endTransmission() == 0;
}

// Listet alle Geräte am Bus auf – hilft bei Verdrahtungsfehlern.
void scanI2cBus() {
  Serial.println("# I2C-Scan:");
  uint8_t found = 0;
  for (uint8_t address = 1; address < 127; address++) {
    if (i2cDevicePresent(address)) {
      Serial.printf("#   Gerät bei 0x%02X\n", static_cast<unsigned>(address));
      found++;
    }
  }
  if (found == 0) {
    Serial.println("#   Kein Gerät gefunden: Versorgung, GND, SDA/SCL und Pins prüfen.");
  }
}

// Gibt die erste antwortende Adresse aus der Liste zurück, sonst 0.
uint8_t findAddress(const uint8_t *addresses, size_t count) {
  for (size_t i = 0; i < count; i++) {
    if (i2cDevicePresent(addresses[i])) {
      return addresses[i];
    }
  }
  return 0;
}

bool initImu() {
  const uint8_t address = findAddress(IMU_ADDRESSES, sizeof(IMU_ADDRESSES));
  if (address == 0 || !imu.begin_I2C(address, &Wire)) {
    Serial.println("# FEHLER: LSM6DSOX nicht gefunden (erwartet bei 0x6A oder 0x6B).");
    return false;
  }
  imu.setAccelRange(LSM6DS_ACCEL_RANGE_4_G);
  imu.setGyroRange(LSM6DS_GYRO_RANGE_500_DPS);
  imu.setAccelDataRate(LSM6DS_RATE_104_HZ);
  imu.setGyroDataRate(LSM6DS_RATE_104_HZ);
  Serial.printf("# LSM6DSOX bereit (0x%02X): +-4 g, +-500 deg/s, 104 Hz\n",
                static_cast<unsigned>(address));
  return true;
}

bool initMag() {
  const uint8_t address = findAddress(MAG_ADDRESSES, sizeof(MAG_ADDRESSES));
  if (address == 0 || !mag.begin_I2C(address, &Wire)) {
    Serial.println("# FEHLER: LIS3MDL nicht gefunden (erwartet bei 0x1C oder 0x1E).");
    return false;
  }
  mag.setPerformanceMode(LIS3MDL_MEDIUMMODE);
  mag.setOperationMode(LIS3MDL_CONTINUOUSMODE);
  mag.setDataRate(LIS3MDL_DATARATE_80_HZ);
  mag.setRange(LIS3MDL_RANGE_4_GAUSS);
  Serial.printf("# LIS3MDL bereit (0x%02X): +-4 Gauss, 80 Hz\n",
                static_cast<unsigned>(address));
  return true;
}

void setup() {
  Serial.begin(SERIAL_BAUD);
  // Bei nativem USB (USB CDC) bis zu 3 s auf den seriellen Monitor warten.
  const uint32_t waitStart = millis();
  while (!Serial && millis() - waitStart < 3000) {
    delay(10);
  }

  Serial.println();
  Serial.println("# Fahrradschloss - IMU-Test (LSM6DSOX + LIS3MDL)");
  Serial.printf("# Chip: %s, Revision %d\n", ESP.getChipModel(),
                static_cast<int>(ESP.getChipRevision()));
  Serial.printf("# I2C: SDA=GPIO%d, SCL=GPIO%d, %lu Hz\n", I2C_SDA, I2C_SCL,
                static_cast<unsigned long>(I2C_FREQ_HZ));

  if (!Wire.begin(I2C_SDA, I2C_SCL, I2C_FREQ_HZ)) {
    Serial.println("# FEHLER: I2C ließ sich nicht starten, Pins prüfen.");
  }
  if (RUN_I2C_SCAN) {
    scanI2cBus();
  }

  // Fehlende Sensoren alle 2 s erneut suchen, z. B. nachdem die Verdrahtung korrigiert wurde.
  while (true) {
    if (!imuReady) imuReady = initImu();
    if (!magReady) magReady = initMag();
    if (imuReady && magReady) break;
    Serial.println("# Neuer Versuch in 2 s ...");
    delay(2000);
  }

  Serial.println("t_ms,ax,ay,az,gx,gy,gz,mx,my,mz,temp_c");
}

void loop() {
  const uint32_t now = millis();
  if (now - lastOutputMs < OUTPUT_INTERVAL_MS) {  // Differenz statt Vergleich: überlauffest
    return;
  }
  lastOutputMs = now;

  sensors_event_t accel, gyro, temp, magnetic;
  imu.getEvent(&accel, &gyro, &temp);
  mag.getEvent(&magnetic);

  // Drehrate liefert die Bibliothek in rad/s, ausgegeben wird deg/s.
  Serial.printf("%lu,%.3f,%.3f,%.3f,%.2f,%.2f,%.2f,%.2f,%.2f,%.2f,%.2f\n",
                static_cast<unsigned long>(now),
                accel.acceleration.x, accel.acceleration.y, accel.acceleration.z,
                gyro.gyro.x * RAD_TO_DEG, gyro.gyro.y * RAD_TO_DEG, gyro.gyro.z * RAD_TO_DEG,
                magnetic.magnetic.x, magnetic.magnetic.y, magnetic.magnetic.z,
                temp.temperature);
}
