// -------- HEALTH SENSOR PINS --------
#include <WiFi.h>
#include <WiFiClientSecure.h>
#include <HTTPClient.h>
#include <Wire.h>
#include <LiquidCrystal_I2C.h>
#include <math.h>
#include "DHT.h"

// ========== WIFI ==========
const char* WIFI_SSID = "Wokwi-GUEST";
const char* WIFI_PASS = "";

// ========== THINGSPEAK ==========
const char* SERVER = "https://api.thingspeak.com/update";
const char* WRITE_API_KEY = "ORYXZVPM7CY1OA0R";
const char* WRITE_API_KEY_2 = "SK6JMZW658CHQ2E8";

// ========== HEALTH SENSOR PINS ==========
#define TEMP_PIN 35
#define HEART_PIN 34
#define OXY_PIN 32

// ========== ROOM SENSOR PINS ==========
#define DHT_PIN 4
#define DHT_TYPE DHT22
#define MQ2_PIN 33

DHT dht(DHT_PIN, DHT_TYPE);

// ========== OUTPUT PINS ==========
#define GREEN_LED 25
#define RED_LED 26
#define BUZZER_PIN 27

// ========== LCD ==========
LiquidCrystal_I2C lcd(0x27, 16, 2);

// ========== NTC SETTINGS ==========
const float R_FIXED = 10000.0;
const float R_NOMINAL = 10000.0;
const float T_NOMINAL = 298.15;
const float BETA = 3950.0;

// ========== HEALTH NORMAL RANGES ==========
const float TEMP_MIN = 35.0;
const float TEMP_MAX = 38.0;

const int HEART_MIN = 73;
const int HEART_MAX = 78;

const int OXY_MIN = 96;
const int OXY_MAX = 100;

// ========== ROOM NORMAL RANGES ==========
const float ROOM_TEMP_MIN = 18.0;
const float ROOM_TEMP_MAX = 30.0;

const float HUMIDITY_MIN = 30.0;
const float HUMIDITY_MAX = 70.0;

const int GAS_THRESHOLD = 2000;

// ========== TIMERS ==========
unsigned long lastUpload1 = 0;
unsigned long lastUpload2 = 0;
unsigned long lastLCD = 0;
unsigned long lastSerial = 0;
unsigned long lastBuzzer = 0;
unsigned long lastRoomRead = 0;

const unsigned long UPLOAD_INTERVAL = 15000;
const unsigned long LCD_INTERVAL = 1000;
const unsigned long SERIAL_INTERVAL = 5000;
const unsigned long BUZZER_INTERVAL = 300;
const unsigned long ROOM_INTERVAL = 2000;

// ========== HEALTH VARIABLES ==========
float temperature = NAN;
int heartRate = 0;
int oxygen = 0;

// ========== ROOM VARIABLES ==========
float roomTemperature = NAN;
float humidity = NAN;
int gasValue = 0;

// ========== ALERT VARIABLES ==========
bool tempAlert = false;
bool heartAlert = false;
bool oxyAlert = false;

bool roomTempAlert = false;
bool humidityAlert = false;
bool gasAlert = false;

bool overallAbnormal = false;
bool previousAbnormal = false;

bool buzzerStatus = false;
bool buzzerSound = false;

int abnormalEventCount = 0;
int lcdPage = 0;

// ========== NTC TEMPERATURE ==========
float readTemperature() {

  int adc = analogRead(TEMP_PIN);

  if (adc <= 0 || adc >= 4095) return NAN;

  float resistance =
      R_FIXED * adc / (4095.0 - adc);

  float steinhart =
      log(resistance / R_NOMINAL) / BETA
      + (1.0 / T_NOMINAL);

  return (1.0 / steinhart) - 273.15;
}

// ========== WIFI CONNECTION ==========
void connectWiFi() {

  WiFi.mode(WIFI_STA);
  WiFi.begin(WIFI_SSID, WIFI_PASS);

  while (WiFi.status() != WL_CONNECTED) {
    delay(300);
  }
}

// ========== ROOM SENSOR READING ==========
void readRoomSensors() {

  if (millis() - lastRoomRead < ROOM_INTERVAL) return;

  lastRoomRead = millis();

  roomTemperature = dht.readTemperature();
  humidity = dht.readHumidity();

  gasValue = analogRead(MQ2_PIN);

  roomTempAlert =
      isnan(roomTemperature) ||
      roomTemperature < ROOM_TEMP_MIN ||
      roomTemperature > ROOM_TEMP_MAX;

  humidityAlert =
      isnan(humidity) ||
      humidity < HUMIDITY_MIN ||
      humidity > HUMIDITY_MAX;

  gasAlert = gasValue > GAS_THRESHOLD;
}

// ========== HEALTH SENSOR READING ==========
void readSensors() {

  temperature = readTemperature();

  heartRate = map(
      analogRead(HEART_PIN), 0, 4095, 50, 120);

  oxygen = map(
      analogRead(OXY_PIN), 0, 4095, 90, 100);

  tempAlert =
      isnan(temperature) ||
      temperature < TEMP_MIN ||
      temperature > TEMP_MAX;

  heartAlert =
      heartRate < HEART_MIN ||
      heartRate > HEART_MAX;

  oxyAlert =
      oxygen < OXY_MIN ||
      oxygen > OXY_MAX;

  readRoomSensors();

  // OVERALL ANOMALY DETECTION
  overallAbnormal =
      tempAlert ||
      heartAlert ||
      oxyAlert ||
      roomTempAlert ||
      humidityAlert ||
      gasAlert;

  // COUNT NEW ABNORMAL EVENTS
  if (overallAbnormal && !previousAbnormal) {
    abnormalEventCount++;
  }

  previousAbnormal = overallAbnormal;

  buzzerStatus = overallAbnormal;

  digitalWrite(GREEN_LED,
               overallAbnormal ? LOW : HIGH);

  digitalWrite(RED_LED,
               overallAbnormal ? HIGH : LOW);
}

// ========== BUZZER ==========
void serviceBuzzer() {

  if (!buzzerStatus) {
    ledcWriteTone(BUZZER_PIN, 0);
    buzzerSound = false;
    return;
  }

  if (millis() - lastBuzzer >= BUZZER_INTERVAL) {

    lastBuzzer = millis();
    buzzerSound = !buzzerSound;

    if (buzzerSound) {
      ledcWriteTone(BUZZER_PIN, 2000);
    } else {
      ledcWriteTone(BUZZER_PIN, 0);
    }
  }
}

// ========== LCD DISPLAY ==========
void updateLCD() {

  if (millis() - lastLCD < LCD_INTERVAL) return;

  lastLCD = millis();
  lcd.clear();

  if (lcdPage == 0) {

    lcd.setCursor(0, 0);
    lcd.print("Temp:");

    if (isnan(temperature)) lcd.print(" ERROR");
    else {
      lcd.print(temperature, 1);
      lcd.print(" C");
    }

    lcd.setCursor(0, 1);
    lcd.print(tempAlert ? "Alert: ABNORMAL" : "Alert: NORMAL");
  }

  else if (lcdPage == 1) {

    lcd.setCursor(0, 0);
    lcd.print("Heart:");
    lcd.print(heartRate);
    lcd.print(" BPM");

    lcd.setCursor(0, 1);
    lcd.print(heartAlert ? "Alert: ABNORMAL" : "Alert: NORMAL");
  }

  else if (lcdPage == 2) {

    lcd.setCursor(0, 0);
    lcd.print("Oxygen:");
    lcd.print(oxygen);
    lcd.print(" %");

    lcd.setCursor(0, 1);
    lcd.print(oxyAlert ? "Alert: ABNORMAL" : "Alert: NORMAL");
  }

  else if (lcdPage == 3) {

    lcd.setCursor(0, 0);
    lcd.print("Room Temp:");

    if (isnan(roomTemperature)) lcd.print(" ERROR");
    else {
      lcd.print(roomTemperature, 1);
      lcd.print(" C");
    }

    lcd.setCursor(0, 1);
    lcd.print(roomTempAlert ? "ANOMALY DETECTED" : "Status: NORMAL");
  }

  else if (lcdPage == 4) {

    lcd.setCursor(0, 0);
    lcd.print("Humidity:");

    if (isnan(humidity)) lcd.print(" ERROR");
    else {
      lcd.print(humidity, 1);
      lcd.print(" %");
    }

    lcd.setCursor(0, 1);
    lcd.print(humidityAlert ? "ANOMALY DETECTED" : "Status: NORMAL");
  }

  else {

    lcd.setCursor(0, 0);
    lcd.print("Gas Value:");
    lcd.print(gasValue);

    lcd.setCursor(0, 1);
    lcd.print(gasAlert ? "GAS ANOMALY!" : "Air: NORMAL");
  }

  lcdPage = (lcdPage + 1) % 6;
}

// ========== SERIAL MONITOR ==========
void printSerial() {

  if (millis() - lastSerial < SERIAL_INTERVAL) return;

  lastSerial = millis();

  Serial.println("\n===== HEALTH MONITORING =====");

  Serial.print("Temperature: ");
  if (isnan(temperature)) Serial.println("ERROR");
  else Serial.println(temperature);

  Serial.print("Temperature Alert: ");
  Serial.println(tempAlert ? "ABNORMAL" : "NORMAL");

  Serial.print("Heart Rate: ");
  Serial.println(heartRate);

  Serial.print("Heart Rate Alert: ");
  Serial.println(heartAlert ? "ABNORMAL" : "NORMAL");

  Serial.print("Oxygen: ");
  Serial.println(oxygen);

  Serial.print("Oxygen Alert: ");
  Serial.println(oxyAlert ? "ABNORMAL" : "NORMAL");

  Serial.println("\n===== ROOM MONITORING =====");

  Serial.print("Room Temperature: ");
  if (isnan(roomTemperature)) Serial.println("ERROR");
  else Serial.println(roomTemperature);

  Serial.print("Humidity: ");
  if (isnan(humidity)) Serial.println("ERROR");
  else Serial.println(humidity);

  Serial.print("MQ-2 Gas Value: ");
  Serial.println(gasValue);

  Serial.print("Room Temperature Alert: ");
  Serial.println(roomTempAlert ? "ANOMALY" : "NORMAL");

  Serial.print("Humidity Alert: ");
  Serial.println(humidityAlert ? "ANOMALY" : "NORMAL");

  Serial.print("Gas Alert: ");
  Serial.println(gasAlert ? "ANOMALY" : "NORMAL");

  Serial.print("Buzzer Status: ");
  Serial.println(buzzerStatus ? "ON" : "OFF");

  Serial.print("Abnormal Event Count: ");
  Serial.println(abnormalEventCount);

  Serial.print("Overall Status: ");
  Serial.println(overallAbnormal ? "ABNORMAL" : "NORMAL");
}

// ========== THINGSPEAK CHANNEL 1 ==========
void uploadChannel1() {

  if (WiFi.status() != WL_CONNECTED) return;

  WiFiClientSecure client;
  client.setInsecure();

  HTTPClient http;

  String url = String(SERVER) +
      "?api_key=" + String(WRITE_API_KEY) +
      "&field1=" + (isnan(temperature) ? "0" : String(temperature, 2)) +
      "&field2=" + String(heartRate) +
      "&field3=" + String(oxygen) +
      "&field4=" + String(tempAlert ? 1 : 0) +
      "&field5=" + String(heartAlert ? 1 : 0) +
      "&field6=" + String(oxyAlert ? 1 : 0) +
      "&field7=" + String(buzzerStatus ? 1 : 0) +
      "&field8=" + String(abnormalEventCount);

  if (http.begin(client, url)) {
    http.GET();
    http.end();
  }
}

// ========== THINGSPEAK CHANNEL 2 ==========
void uploadChannel2() {

  if (WiFi.status() != WL_CONNECTED) return;

  WiFiClientSecure client;
  client.setInsecure();

  HTTPClient http;

  String url = String(SERVER) +
      "?api_key=" + String(WRITE_API_KEY_2) +
      "&field1=" + (isnan(roomTemperature) ? "0" : String(roomTemperature, 2)) +
      "&field2=" + (isnan(humidity) ? "0" : String(humidity, 2)) +
      "&field3=" + String(gasValue) +
      "&field4=" + String(roomTempAlert ? 1 : 0) +
      "&field5=" + String(humidityAlert ? 1 : 0) +
      "&field6=" + String(gasAlert ? 1 : 0) +
      "&field7=" + String(roomTempAlert || humidityAlert || gasAlert ? 1 : 0);

  if (http.begin(client, url)) {
    http.GET();
    http.end();
  }
}

// ========== SETUP ==========
void setup() {

  Serial.begin(115200);

  analogReadResolution(12);

  pinMode(GREEN_LED, OUTPUT);
  pinMode(RED_LED, OUTPUT);
  pinMode(MQ2_PIN, INPUT);

  dht.begin();

  digitalWrite(GREEN_LED, LOW);
  digitalWrite(RED_LED, LOW);

  ledcAttach(BUZZER_PIN, 2000, 8);
  ledcWriteTone(BUZZER_PIN, 0);

  Wire.begin(21, 22);

  lcd.init();
  lcd.backlight();

  lcd.setCursor(0, 0);
  lcd.print("Health Monitoring");

  lcd.setCursor(0, 1);
  lcd.print("Connecting WiFi");

  connectWiFi();

  lcd.clear();
  lcd.print("WiFi Connected");

  delay(1000);

  // Initial room sensor reading
  lastRoomRead = millis() - ROOM_INTERVAL;
  readSensors();
}

// ========== MAIN LOOP ==========
void loop() {

  readSensors();

  serviceBuzzer();
  updateLCD();
  printSerial();

  if (millis() - lastUpload1 >= UPLOAD_INTERVAL) {

    lastUpload1 = millis();
    uploadChannel1();
  }

  if (millis() - lastUpload2 >= UPLOAD_INTERVAL) {

    lastUpload2 = millis();
    uploadChannel2();
  }
}
