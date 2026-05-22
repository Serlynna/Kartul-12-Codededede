#include <Wire.h>
#include <LiquidCrystal_I2C.h>


const int soilPin = 34;
LiquidCrystal_I2C lcd(0x27, 16, 2);


void setup() {
  Serial.begin(115200);
  analogSetAttenuation(ADC_11db);
  pinMode(soilPin, INPUT);
 
  Wire.begin(21, 22);
  lcd.init();
  lcd.backlight();
 
  lcd.print("🔧 CALIBRATION");
  lcd.setCursor(0, 1);
  lcd.print("Check Serial!");
  delay(2000);
}


void loop() {
  int raw = analogRead(soilPin);
  Serial.printf("🔬 RAW: %d\n", raw);
 
  lcd.clear();
  lcd.setCursor(0, 0);
  lcd.print("RAW:");
  lcd.print(raw);
  lcd.setCursor(0, 1);
  lcd.print("Air=DRY Water=WET");
 
  delay(1000);
}
