#include <WiFi.h>
#include <HTTPClient.h>
#include <Wire.h>
#include <LiquidCrystal_I2C.h>

const char* ssid = "quack";
const char* password = "liniiiil27";
const char* webAppUrl = "https://script.google.com/macros/s/AKfycbzr0MCvxXsntZ1tU0PXaYZTMZ8hHJ4djpnzMnL1UDH3CNLgAFhn9HwgKscb32ooYVpy/exec";

// 🌱 Sensor & Timing
const int soilPin = 34;
const unsigned long interval = 5000; // 5 seconds
const int DRY_VALUE = 2604;  // Calibrate: dry soil reading
const int WET_VALUE = 989;  // Calibrate: wet soil reading

// 🖥️ LCD Setup (16x2, I2C address usually 0x27 or 0x3F)
LiquidCrystal_I2C lcd(0x27, 16, 2); // Try 0x3F if nothing displays

// 📊 Display helper function
void updateLCD(int moisture, bool wifiConnected) {
  lcd.clear();
  lcd.setCursor(0, 0);
  lcd.print("Soil Moisture:");
  
  lcd.setCursor(0, 1);
  lcd.print(moisture);
  lcd.print("% ");
  
  lcd.setCursor(14, 1);
  if (wifiConnected) {
    lcd.print("OK"); 
  } else {
    lcd.print("x");
  }
}

void setup() {
  Serial.begin(115200);
  analogSetAttenuation(ADC_11db); // 0-3.3V range
  pinMode(soilPin, INPUT);

  // 🔌 Initialize LCD
  Wire.begin(21, 22); // SDA=GPIO21, SCL=GPIO22 (ESP32 default)
  lcd.init();
  lcd.backlight();
  
  // Create custom characters (fixed syntax)
  uint8_t wifiIcon[8] = {0x0,0x0,0x4,0xE,0x1F,0x1F,0xE,0x4}; 
  uint8_t fullBar[8] = {0x1F,0x1F,0x1F,0x1F,0x1F,0x1F,0x1F,0x1F};
  lcd.createChar(0, wifiIcon);
  lcd.createChar(1, fullBar);
  
  lcd.setCursor(0, 0);
  lcd.print("Connecting...");

  // 📡 Wi-Fi Connection
  WiFi.begin(ssid, password);
  while (WiFi.status() != WL_CONNECTED) {
    delay(500);
    Serial.print(".");
    lcd.setCursor(12, 1);
    lcd.print(".");
  }
  
  lcd.clear();
  lcd.print("✅ Connected!");
  delay(1500);
  Serial.println("\n🌐 IP: " + WiFi.localIP().toString());
}

void loop() {
  bool wifiOK = (WiFi.status() == WL_CONNECTED);
  
  if (wifiOK) {
    int rawValue = analogRead(soilPin);
    int moisture = map(rawValue, DRY_VALUE, WET_VALUE, 0, 100);
    moisture = constrain(moisture, 0, 100);

    Serial.printf("📊 Raw: %d | Moisture: %d%%\n", rawValue, moisture);
    updateLCD(moisture, true);
    sendToGoogleSheets(moisture);
  } else {
    Serial.println("📡 Wi-Fi lost. Reconnecting...");
    updateLCD(0, false);
    WiFi.reconnect();
    delay(2000);
  }
  
  delay(interval);
}

void sendToGoogleSheets(int moisture) {
  HTTPClient http;
  http.begin(webAppUrl);
  http.addHeader("Content-Type", "application/json");

  String payload = "{\"moisture\": " + String(moisture) + "}";
  int code = http.POST(payload);

  if (code > 0) {
    Serial.println("📤 Sheets: " + http.getString());
  } else {
    Serial.printf("❌ HTTP %d\n", code);
  
    lcd.setCursor(14, 1);
    lcd.print("!");
    delay(1000);
    updateLCD(moisture, true); // Restore display
  }
  http.end();
}