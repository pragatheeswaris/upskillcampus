#include <Wire.h>
#include "Adafruit_HTU21DF.h"
#include "RTClib.h"
#include "FS.h"
#include "SD.h"
#include "SPI.h"
#include <WiFi.h>
#include <HTTPClient.h>


const char* WIFI_SSID = "Praga";
const char* WIFI_PASSWORD = "pragathi20";
const char* firebaseHost = "https://iotdatalogger-c524b-default-rtdb.firebaseio.com/";

Adafruit_HTU21DF htu = Adafruit_HTU21DF();
RTC_DS3231 rtc;
#define SD_CS 5

const uint32_t LOG_INTERVAL_MS = 5000; // 5 seconds
uint32_t lastLogMillis = 0;

String currentDateFile = "";

void setup() {
  Serial.begin(115200);
  delay(1000);

  Serial.println("\nStarting system...");

    if (!htu.begin()) {
    Serial.println("ERROR: Couldn't find HTU21D/HTU2X sensor!");
    while (1) { delay(1000); }
  }
  Serial.println("HTU2X sensor OK.");

    if (!rtc.begin()) {
    Serial.println("ERROR: Couldn't find RTC DS3231!");
    while (1) { delay(1000); }
  }
  if (rtc.lostPower()) {
    Serial.println("RTC lost power - setting to compile time.");
    rtc.adjust(DateTime(F(__DATE__), F(__TIME__)));
  }
  Serial.println("RTC OK.");

   if (!SD.begin(SD_CS)) {
    Serial.println("ERROR: SD card mount failed!");
    while (1) { delay(1000); }
  }
  Serial.println("SD card initialized.");

   connectWiFi();

  Serial.println("Setup complete.\n");
}

void loop() {
  uint32_t nowMs = millis();
  if (nowMs - lastLogMillis < LOG_INTERVAL_MS) return;
  lastLogMillis = nowMs;

  float temp = htu.readTemperature();
  float hum  = htu.readHumidity();

  DateTime now = rtc.now();
  char dateStr[11]; 
  char timeStr[9];  
  sprintf(dateStr, "%04d-%02d-%02d", now.year(), now.month(), now.day());
  sprintf(timeStr, "%02d:%02d:%02d", now.hour(), now.minute(), now.second());

  String logFileName = "/log_" + String(dateStr) + ".csv";
  if (logFileName != currentDateFile) {
    currentDateFile = logFileName;
    ensureFileHeader(currentDateFile);
  }

  bool sdOK = appendToSD(currentDateFile.c_str(), dateStr, timeStr, temp, hum);
  if (sdOK) Serial.println("Logged to SD.");
  else      Serial.println("Failed to log to SD.");

  bool uploaded = false;
  if (WiFi.status() == WL_CONNECTED) {
    uploaded = uploadToFirebase(dateStr, timeStr, temp, hum);
    if (uploaded) Serial.println("Uploaded to Firebase.\n");
    else Serial.println("Firebase upload failed.\n");
  } else {
    Serial.println("WiFi not connected - retrying...");
    connectWiFi();
  }
}
void connectWiFi() {
  if (WiFi.status() == WL_CONNECTED) return;
  Serial.print("Connecting to WiFi: ");
  Serial.println(WIFI_SSID);
  WiFi.mode(WIFI_STA);
  WiFi.begin(WIFI_SSID, WIFI_PASSWORD);

  uint32_t start = millis();
  while (millis() - start < 8000) {
    if (WiFi.status() == WL_CONNECTED) {
      Serial.print("WiFi connected, IP: ");
      Serial.println(WiFi.localIP());
      return;
    }
    delay(200);
  }
  Serial.println("WiFi connect timed out.");
}

void ensureFileHeader(String fileName) {
  if (!SD.exists(fileName)) {
    File file = SD.open(fileName, FILE_WRITE);
    if (file) {
      file.println("Date,Time,Temperature(C),Humidity(%),Uploaded");
      file.close();
    }
  }
}

bool appendToSD(const char* fileName, const char* dateStr, const char* timeStr, float temp, float hum) {
  File file = SD.open(fileName, FILE_APPEND);
  if (!file) return false;
  file.print(dateStr); file.print(",");
  file.print(timeStr); file.print(",");
  file.print(temp, 2); file.print(",");
  file.print(hum, 2); file.print(",");
  file.println("true"); // logged successfully
  file.close();
  return true;
}


bool uploadToFirebase(const char* dateStr, const char* timeStr, float temp, float hum) {
  if (strlen(firebaseHost) == 0) return false;

  HTTPClient http;

  String timeKey = String(timeStr);
  timeKey.replace(":", "-");
  String url = String(firebaseHost) + "/logs/" + String(dateStr) + "/" + timeKey + ".json";

  http.begin(url);
  http.addHeader("Content-Type", "application/json");

  String payload = "{";
  payload += "\"date\":\"" + String(dateStr) + "\",";
  payload += "\"time\":\"" + String(timeStr) + "\",";
  payload += "\"temperature\":" + String(temp, 2) + ",";
  payload += "\"humidity\":" + String(hum, 2);
  payload += "}";

  int httpCode = http.PUT(payload);
  if (httpCode > 0) {
    Serial.print("Firebase HTTP code: "); Serial.println(httpCode);
    http.end();
    return (httpCode == 200 || httpCode == 201);
  } else {
    Serial.print("HTTP PUT failed, error: ");
    Serial.println(http.errorToString(httpCode));
    http.end();
    return false;
  }
}
