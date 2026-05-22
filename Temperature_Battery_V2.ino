#include <WiFi.h>
#include <HTTPClient.h>
#include <Wire.h>
#include <LiquidCrystal_I2C.h>
#include <OneWire.h>
#include <DallasTemperature.h>
#include <ArduinoJson.h>

// --- WIFI CREDENTIALS ---
const char* ssid = "quack";
const char* password = "liniiiil27";

// --- GOOGLE APPS SCRIPT URL ---
const char* serverUrl = "https://script.google.com/macros/s/AKfycbxrhgh1s8trdUctudUnPC0m7p45e5cBYuPhws5upTnx4SoLS2VoieSIliXtXNQnVEGA/exec";

// --- PIN DEFINITIONS ---
#define DS18B20_PIN 4
#define I2C_ADDR 0x27
#define LED_PIN 2
#define VCC_SENSE_PIN 35      // ADC pin reading ESP32 input voltage
#define LOG_INTERVAL 5000    

// --- INPUT VOLTAGE → BATTERY CAPACITY MAPPING ---
#define VOLTAGE_DIVIDER_RATIO 2.0      // e.g., two 100kΩ resistors: ratio = (R1+R2)/R2
#define VCC_FULL_VOLTAGE 4.2           // Voltage = 100% "battery"
#define VCC_EMPTY_VOLTAGE 3.0          // Voltage = 0% "battery" (cutoff)
#define VCC_LOW_THRESHOLD 3.3          // Warning threshold for low capacity

// --- OBJECTS ---
LiquidCrystal_I2C lcd(I2C_ADDR, 16, 2);
OneWire oneWire(DS18B20_PIN);
DallasTemperature sensors(&oneWire);

// --- TIMING ---
unsigned long lastLogTime = 0;
unsigned long lastLCDUpdate = 0;
unsigned long lastLEDUpdate = 0;
bool wifiConnected = false;

// --- LED PWM (ESP32 Core 3.0+) ---
int ledChannel = -1;

// === FUNCTION PROTOTYPES ===
float readInputVoltage();            
int voltageToCapacityPercent(float voltage); 
void updateCapacityLED(int percent);
void updateLCD(float temp, int capacity);
void sendToGoogleSheets(float temperature, float inputVoltage, int capacityPercent);

void setup() {
  Serial.begin(19200);
  
  // Initialize LCD
  lcd.init();
  lcd.backlight();
  lcd.setCursor(0, 0);
  lcd.print("WiFi: 2.4GHz only");
  lcd.setCursor(0, 1);
  lcd.print("Connecting...");
  
  // Initialize Temperature Sensor
  sensors.begin();
  
  // Configure ADC for voltage reading (wider range for accuracy)
  analogSetAttenuation(ADC_11db);
  
  // Configure LED PWM for capacity indicator
  ledChannel = ledcAttach(LED_PIN, 5000, 8);
  if (ledChannel >= 0) {
    updateCapacityLED(100);
  }
  
  // Connect to WiFi
  Serial.println("\n=== ESP32 Temp+VCC Logger ===");
  Serial.println("Note: ESP32 only supports 2.4GHz WiFi");
  Serial.print("Connecting to ");
  Serial.println(ssid);
  
  WiFi.begin(ssid, password);
  int retry = 0;
  while (WiFi.status() != WL_CONNECTED && retry < 20) {
    delay(500);
    Serial.print(".");
    retry++;
  }
  
  if (WiFi.status() == WL_CONNECTED) {
    wifiConnected = true;
    lcd.clear();
    lcd.setCursor(0, 0);
    lcd.print("WiFi: Connected!");
    lcd.setCursor(0, 1);
    lcd.print(WiFi.localIP());
    Serial.println("\n✅ WiFi connected!");
    Serial.print("IP Address: ");
    Serial.println(WiFi.localIP());
  } else {
    lcd.clear();
    lcd.setCursor(0, 0);
    lcd.print("WiFi: Failed!");
    lcd.setCursor(0, 1);
    lcd.print("Check 2.4GHz!");
    Serial.println("\n❌ WiFi connection failed!");
  }
  
  delay(2000);
  lcd.clear();
}

void loop() {
  // --- READ TEMPERATURE ---
  sensors.requestTemperatures();
  float tempC = sensors.getTempCByIndex(0);

  // --- READ INPUT VOLTAGE (interpreted as battery capacity) ---
  float inputVoltage = readInputVoltage();
  int capacityPercent = voltageToCapacityPercent(inputVoltage);

  // --- UPDATE LCD (1s) ---
  if (millis() - lastLCDUpdate >= 1000) {
    lastLCDUpdate = millis();
    updateLCD(tempC, capacityPercent);
  }

  // --- UPDATE LED (500ms) ---
  if (ledChannel >= 0 && millis() - lastLEDUpdate >= 500) {
    lastLEDUpdate = millis();
    updateCapacityLED(capacityPercent);
  }

  // --- SEND DATA (5s) ---
  if (wifiConnected && millis() - lastLogTime >= LOG_INTERVAL) {
    lastLogTime = millis();
    sendToGoogleSheets(tempC, inputVoltage, capacityPercent);
  }

  delay(50);
}

// === FUNCTION DEFINITIONS ===

/**
 * Reads the actual voltage supplied to the ESP32 board.
 * Assumes a voltage divider is used to scale input voltage to ≤3.3V for ADC.
 * Returns the reconstructed input voltage (before the divider).
 */
float readInputVoltage() {
  int raw = analogRead(VCC_SENSE_PIN);
  float adcVoltage = raw * (3.3 / 4095.0);  // Convert ADC reading to voltage at pin
  return adcVoltage * VOLTAGE_DIVIDER_RATIO; // Reconstruct actual input voltage
}

/**
 * Maps the measured input voltage to a "battery capacity" percentage.
 * Uses linear approximation between VCC_EMPTY_VOLTAGE and VCC_FULL_VOLTAGE.
 * For better accuracy, replace with a Li-ion discharge curve lookup table.
 */
int voltageToCapacityPercent(float voltage) {
  if (voltage >= VCC_FULL_VOLTAGE) return 100;
  if (voltage <= VCC_EMPTY_VOLTAGE) return 0;
  return map(voltage * 100, 
             VCC_EMPTY_VOLTAGE * 100, 
             VCC_FULL_VOLTAGE * 100, 
             0, 100);
}

/**
 * Updates LED brightness/pattern based on capacity percentage.
 * 🔴 ≤15%: Fast blink | 🟡 ≤40%: Gentle pulse | 🟢 >40%: Brightness ∝ %
 */
void updateCapacityLED(int percent) {
  if (ledChannel < 0) return;
  
  // 🔴 Critical/low capacity: fast blink
  if (percent <= 15) {
    static bool blinkState = false;
    blinkState = !blinkState;
    ledcWrite(ledChannel, blinkState ? 255 : 0);
    return;
  }
  
  // 🟡 Medium capacity: gentle pulse
  if (percent <= 40) {
    static uint8_t pulse = 100;
    static bool direction = true;
    pulse += direction ? 3 : -3;
    if (pulse >= 180) direction = false;
    if (pulse <= 80) direction = true;
    ledcWrite(ledChannel, pulse);
    return;
  }
  
  // 🟢 Good capacity: brightness proportional to %
  int brightness = map(percent, 40, 100, 100, 255);
  ledcWrite(ledChannel, brightness);
}

/**
 * Updates LCD with temperature and capacity percentage.
 * Shows "LOW!" warning when capacity ≤15%.
 */
void updateLCD(float temp, int capacity) {
  // Row 0: Temperature
  lcd.setCursor(0, 0);
  lcd.print("Temp:");
  if (temp == -127.00) {
    lcd.print("Err   ");
  } else {
    lcd.print(temp, 1);
    lcd.print((char)223);  // degree symbol
    lcd.print("C ");
  }
  
  // Row 1: Capacity (interpreted from input voltage)
  lcd.setCursor(0, 1);
  lcd.print("Cap:");
  lcd.print(capacity);
  lcd.print("%   ");
  
  // Low capacity warning
  if (capacity <= 15) {
    lcd.setCursor(10, 1);
    lcd.print("LOW!");
  } else {
    lcd.setCursor(10, 1);
    lcd.print("    ");
  }
}

/**
 * Sends temperature + input voltage + capacity % to Google Sheets.
 * Note: "battery_voltage" in payload is the actual measured input voltage.
 */
void sendToGoogleSheets(float temperature, float inputVoltage, int capacityPercent) {
  if (WiFi.status() != WL_CONNECTED) {
    Serial.println("WiFi disconnected - skipping log");
    return;
  }

  StaticJsonDocument<250> doc;
  doc["timestamp"] = millis();
  doc["temperature"] = temperature;
  doc["battery_voltage"] = inputVoltage;      // Actual measured input voltage
  doc["battery_percent"] = capacityPercent;   // Capacity % derived from voltage
  
  String jsonString;
  serializeJson(doc, jsonString);

  HTTPClient https;
  Serial.print("Sending: ");
  Serial.println(jsonString);
  
  https.begin(serverUrl);
  https.addHeader("Content-Type", "application/json");
  
  int httpCode = https.POST(jsonString);
  
  if (httpCode > 0) {
    String response = https.getString();
    Serial.print("HTTP Code: ");
    Serial.println(httpCode);
    Serial.print("Response: ");
    Serial.println(response);
    
    if (httpCode == 200) {
      lcd.setCursor(13, 0);
      lcd.print("OK");
      delay(300);
      lcd.setCursor(13, 0);
      lcd.print("  ");
    }
  } else {
    Serial.print("HTTPS failed: ");
    Serial.println(https.errorToString(httpCode));
    lcd.setCursor(13, 0);
    lcd.print("ER");
    delay(300);
    lcd.setCursor(13, 0);
    lcd.print("  ");
  }
  https.end();
}