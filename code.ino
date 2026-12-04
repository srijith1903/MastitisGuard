#include <WiFi.h>
#include <HTTPClient.h>
#include <Wire.h>
#include <OneWire.h>
#include <DallasTemperature.h>
#include <Adafruit_GFX.h>
#include <Adafruit_SSD1306.h>
#include <math.h>
#include <SPI.h>
#include <MFRC522.h>
#include <DHT.h>

// ==================================================
// WIFI
// ==================================================

const char* WIFI_SSID = "Srijith";
const char* WIFI_PASS = "srinetra";

// ==================================================
// THINGSPEAK CHANNEL API KEYS
// ==================================================

const char* TS_KEYS[3] = {
  "SHEKI4UHZYIGDRRS",
  "H4SAXPHJGC16XKON",
  "VBHEHUSXW6OJB3VA"
};

// ==================================================
// PINS
// ==================================================

const int PIN_ADC = 34;
const int PIN_DRIVE = 25;
const int PIN_TEMP = 4;

const int SDA_PIN = 21;
const int SCL_PIN = 22;

// ==================================================
// DHT11
// ==================================================

#define DHT_PIN 26
#define DHT_TYPE DHT11

DHT dht(DHT_PIN, DHT_TYPE);

// ==================================================
// RFID
// ==================================================

#define RFID_SS 5
#define RFID_RST 27

MFRC522 rfid(RFID_SS, RFID_RST);

// ==================================================
// EC PARAMETERS
// ==================================================

const float VCC = 3.3;
const float R_FIXED = 1000.0;

// ==================================================
// DS18B20
// ==================================================

OneWire oneWire(PIN_TEMP);
DallasTemperature tempSensors(&oneWire);

// ==================================================
// OLED
// ==================================================

Adafruit_SSD1306 display(128, 64, &Wire, -1);

bool oledOk = false;

// ==================================================
// MPU6050
// ==================================================

#define MPU6050_ADDR 0x68

#define PWR_MGMT_1 0x6B
#define ACCEL_XOUT_H 0x3B

bool mpuOk = false;

// ==================================================
// COW SELECTION
// ==================================================

// 0 = No cow selected
// 1 = Cow 1
// 2 = Cow 2
// 3 = Cow 3

int cow_id = 0;

unsigned long lastUpload = 0;

const unsigned long uploadInterval = 16000;

// ==================================================
// MPU6050 FUNCTIONS
// ==================================================

void mpuWriteByte(uint8_t reg, uint8_t data) {

  Wire.beginTransmission(MPU6050_ADDR);

  Wire.write(reg);
  Wire.write(data);

  Wire.endTransmission();
}

bool mpuBegin() {

  mpuWriteByte(PWR_MGMT_1, 0x00);

  delay(100);

  Wire.beginTransmission(MPU6050_ADDR);

  return Wire.endTransmission() == 0;
}

// --------------------------------------------------

void readMPU(float &ax, float &ay, float &az) {

  Wire.beginTransmission(MPU6050_ADDR);

  Wire.write(ACCEL_XOUT_H);

  Wire.endTransmission(false);

  Wire.requestFrom(MPU6050_ADDR, 6, true);

  if (Wire.available() < 6) {

    ax = 0;
    ay = 0;
    az = 0;

    return;
  }

  int16_t rawAx = Wire.read() << 8 | Wire.read();

  int16_t rawAy = Wire.read() << 8 | Wire.read();

  int16_t rawAz = Wire.read() << 8 | Wire.read();

  ax = rawAx / 16384.0;
  ay = rawAy / 16384.0;
  az = rawAz / 16384.0;
}

// --------------------------------------------------

float readActivity() {

  if (!mpuOk) {

    return 0;
  }

  float ax, ay, az;

  readMPU(ax, ay, az);

  float activity = sqrt(
    ax * ax +
    ay * ay +
    az * az
  );

  return activity;
}

// ==================================================
// RFID IDENTIFICATION
// ==================================================

int identifyCow() {

  if (!rfid.PICC_IsNewCardPresent()) {

    return 0;
  }

  if (!rfid.PICC_ReadCardSerial()) {

    return 0;
  }

  String uid = "";

  for (byte i = 0; i < rfid.uid.size; i++) {

    if (rfid.uid.uidByte[i] < 0x10) {

      uid += "0";
    }

    uid += String(rfid.uid.uidByte[i], HEX);

    if (i < rfid.uid.size - 1) {

      uid += " ";
    }
  }

  uid.toUpperCase();

  Serial.print("RFID UID: ");

  Serial.println(uid);

  int detectedCow = 0;

  // COW 1

  if (uid == "F5 AB 79 ED") {

    detectedCow = 1;
  }

  // COW 2

  else if (uid == "35 76 FE F1") {

    detectedCow = 2;
  }

  // COW 3

  else if (uid == "D1 1B 0B 68") {

    detectedCow = 3;
  }

  else {

    Serial.println("Unknown RFID Card - Ignored");
  }

  rfid.PICC_HaltA();

  rfid.PCD_StopCrypto1();

  return detectedCow;
}

// ==================================================
// SETUP
// ==================================================

void setup() {

  Serial.begin(115200);

  delay(1000);

  // EC

  pinMode(PIN_ADC, INPUT);

  pinMode(PIN_DRIVE, OUTPUT);

  // I2C

  Wire.begin(SDA_PIN, SCL_PIN);

  // OLED

  if (display.begin(SSD1306_SWITCHCAPVCC, 0x3C)) {

    oledOk = true;

    display.clearDisplay();

    display.setTextColor(SSD1306_WHITE);

    display.setTextSize(1);

    display.setCursor(0, 0);

    display.println("MastitisGuard");

    display.println("Starting...");

    display.display();
  }

  // DS18B20

  tempSensors.begin();

  // DHT11

  dht.begin();

  // MPU6050

  mpuOk = mpuBegin();

  if (mpuOk) {

    Serial.println("MPU6050 OK");

  } else {

    Serial.println("MPU6050 NOT FOUND");
  }

  // RFID

  SPI.begin(18, 19, 23, 5);

  rfid.PCD_Init();

  delay(100);

  Serial.println("RFID READY");

  // WIFI

  WiFi.begin(WIFI_SSID, WIFI_PASS);

  Serial.print("WiFi");

  while (WiFi.status() != WL_CONNECTED) {

    delay(500);

    Serial.print(".");
  }

  Serial.println();

  Serial.println("WiFi OK");

  Serial.print("IP: ");

  Serial.println(WiFi.localIP());

  Serial.println("-------------------------");

  Serial.println("Scan RFID card");

  Serial.println("Cow 1 / Cow 2 / Cow 3");

  Serial.println("-------------------------");
}

// ==================================================
// EC READING
// ==================================================

float readEc() {

  digitalWrite(PIN_DRIVE, LOW);

  delay(50);

  long sum = 0;

  for (int i = 0; i < 20; i++) {

    sum += analogRead(PIN_ADC);

    delay(2);
  }

  float voltage =
    (sum / 20.0 / 4095.0) * VCC;

  digitalWrite(PIN_DRIVE, HIGH);

  delay(20);

  pinMode(PIN_DRIVE, INPUT);

  delay(10);

  pinMode(PIN_DRIVE, OUTPUT);

  if (voltage <= 0.05 || voltage >= 3.25) {

    return 0;
  }

  float rMilk =
    R_FIXED * voltage / (VCC - voltage);

  if (rMilk > 1) {

    return 1000.0 / rMilk;
  }

  return 0;
}

// ==================================================
// RISK CALCULATION
// ==================================================

int calcRisk(float ec, float tempC) {

  if (ec >= 2.5 || tempC >= 39.5)

    return 3;

  if (ec >= 1.5 || tempC >= 39.0)

    return 2;

  if (ec >= 0.8)

    return 1;

  return 0;
}

// ==================================================
// THINGSPEAK UPLOAD
// ==================================================

void uploadThingSpeak(

  float ec,
  float tempC,
  float activity,
  float dhtTemp,
  float humidity,
  int risk,
  int alertFlag

) {

  if (cow_id < 1 || cow_id > 3) {

    Serial.println("No cow selected");

    return;
  }

  if (WiFi.status() != WL_CONNECTED) {

    Serial.println("No WiFi");

    return;
  }

  HTTPClient http;

  String url =
    "http://api.thingspeak.com/update?api_key=";

  url += TS_KEYS[cow_id - 1];

  // FIELD 1 - ELECTRICAL CONDUCTIVITY

  url += "&field1=" + String(ec, 3);

  // FIELD 2 - DS18B20 TEMPERATURE

  url += "&field2=" + String(tempC, 2);

  // FIELD 3 - MPU6050 ACTIVITY

  url += "&field3=" + String(activity, 2);

  // FIELD 4 - DHT11 FIELD TEMPERATURE

  url += "&field4=" + String(dhtTemp, 2);

  // FIELD 5 - DHT11 FIELD HUMIDITY

  url += "&field5=" + String(humidity, 2);

  http.begin(url);

  int code = http.GET();

  String response = http.getString();

  http.end();

  Serial.print("Cow: ");

  Serial.println(cow_id);

  Serial.print("ThingSpeak HTTP: ");

  Serial.println(code);

  Serial.print("ThingSpeak Entry ID: ");

  Serial.println(response);
}

// ==================================================
// LOOP
// ==================================================

void loop() {

  // -----------------------------------------------
  // RFID SCANNING
  // -----------------------------------------------

  int detectedCow = identifyCow();

  if (detectedCow >= 1 && detectedCow <= 3) {

    cow_id = detectedCow;

    Serial.println();

    Serial.println("========================");

    Serial.print("SELECTED COW: ");

    Serial.println(cow_id);

    Serial.println("========================");

    // Trigger immediate upload

    lastUpload = millis() - uploadInterval;
  }

  // -----------------------------------------------
  // EC
  // -----------------------------------------------

  float ec = readEc();

  // -----------------------------------------------
  // DS18B20
  // -----------------------------------------------

  tempSensors.requestTemperatures();

  float tempC =
    tempSensors.getTempCByIndex(0);

  if (tempC == -127 || tempC == 85) {

    tempC = 0;
  }

  // -----------------------------------------------
  // MPU6050
  // -----------------------------------------------

  float activity = readActivity();

  // -----------------------------------------------
  // DHT11
  // -----------------------------------------------

  float humidity = dht.readHumidity();

  float dhtTemp = dht.readTemperature();

  if (isnan(humidity)) {

    humidity = 0;
  }

  if (isnan(dhtTemp)) {

    dhtTemp = 0;
  }

  // -----------------------------------------------
  // RISK
  // -----------------------------------------------

  int risk = calcRisk(ec, tempC);

  int alertFlag = (risk >= 2) ? 1 : 0;

  // -----------------------------------------------
  // SERIAL MONITOR
  // -----------------------------------------------

  Serial.print("Cow=");

  if (cow_id == 0) {

    Serial.print("NONE");

  } else {

    Serial.print(cow_id);
  }

  Serial.print(" EC=");

  Serial.print(ec, 3);

  Serial.print(" T=");

  Serial.print(tempC, 1);

  Serial.print("C ACT=");

  Serial.print(activity, 2);

  Serial.print(" FIELD_T=");

  Serial.print(dhtTemp, 1);

  Serial.print("C HUM=");

  Serial.print(humidity, 1);

  Serial.print("% RISK=");

  Serial.println(risk);

  // -----------------------------------------------
  // OLED
  // -----------------------------------------------

  if (oledOk) {

    display.clearDisplay();

    display.setCursor(0, 0);

    display.print("Cow:");

    if (cow_id == 0) {

      display.print("SCAN RFID");

    } else {

      display.print(cow_id);
    }

    display.print(" R:");

    display.print(risk);

    display.setCursor(0, 14);

    display.print("EC:");

    display.print(ec, 3);

    display.setCursor(0, 26);

    display.print("DS18B20:");

    display.print(tempC, 1);

    display.print("C");

    display.setCursor(0, 38);

    display.print("ACT:");

    display.print(activity, 2);

    display.setCursor(0, 50);

    display.print("H:");

    display.print(humidity, 0);

    display.print("% WiFi:");

    display.print(
      WiFi.status() == WL_CONNECTED
      ? "OK"
      : "NO"
    );

    display.display();
  }

  // -----------------------------------------------
  // THINGSPEAK UPLOAD
  // -----------------------------------------------

  if (cow_id >= 1 && cow_id <= 3) {

    if (millis() - lastUpload >= uploadInterval) {

      uploadThingSpeak(

        ec,
        tempC,
        activity,
        dhtTemp,
        humidity,
        risk,
        alertFlag

      );

      lastUpload = millis();
    }
  }

  delay(1000);
}