#include <Wire.h>
#include <LiquidCrystal_I2C.h>
#include <SPI.h>
#include <MFRC522.h>
#include <DHT.h>
#include <Servo.h>

// LCD I2C
LiquidCrystal_I2C lcd(0x27, 16, 2);

// RFID
#define SS_PIN    PA4
#define RST_PIN   PB10
MFRC522 rfid(SS_PIN, RST_PIN);

// DHT11
#define DHTPIN    PB5
#define DHTTYPE   DHT11
DHT dht(DHTPIN, DHTTYPE);

// Nút nhấn
#define BUTTON_DHT_PIN PB11
#define BUTTON_ADC_PIN PB12
#define BUTTON_LED_PIN PB14
#define BUTTON_SERVO1_PIN PB15
#define BUTTON_SERVO2_PIN PA11
#define BUTTON_MODE_PIN PA0  // Nút đổi chế độ hiển thị RFID/DHT11

// LED PWM
#define LED1 PA3
#define LED2 PA8
#define LED3 PB0
#define LED4 PB1

// Servo
Servo servo1;
Servo servo2;
int angle1 = 0, angle2 = 0;

// UID hợp lệ
byte validUID[][4] = {
  {0xE3, 0xB5, 0xA6, 0xA9},
  {0x6F, 0xD3, 0xD3, 0xC4}
};
const int validUIDCount = sizeof(validUID) / sizeof(validUID[0]);

// Cờ nút nhấn (volatile vì dùng trong ISR)
volatile bool buttonDHTPressed = false;
volatile bool buttonADCPressed = false;
volatile bool buttonLEDTogglePressed = false;
volatile bool rawServo1Flag = false;
volatile bool rawServo2Flag = false;
volatile bool buttonModePressed = false;

// Debounce
unsigned long lastButtonDHTPress = 0, lastButtonADCPress = 0, lastButtonLEDPress = 0;
unsigned long lastDebounceServo1 = 0, lastDebounceServo2 = 0;
unsigned long lastModePress = 0;
const unsigned long debounceDelay = 200;

// Trạng thái
int mode = 0;          // 0: chờ quẹt thẻ, 1: DHT11, 2: ADC, 3: Servo1, 4: Servo2
bool ledsOn = false;
int displayMode = 0;   // 0: Hiển thị RFID, 1: Hiển thị DHT11

// Timeout
unsigned long lastActivityTime = 0;
const unsigned long inactivityTimeout = 30000;

// --- NGẮT NÚT ---
void handleButtonDHTPress() { buttonDHTPressed = true; }
void handleButtonADCPress() { buttonADCPressed = true; }
void handleButtonLEDTogglePress() { buttonLEDTogglePressed = true; }
void handleServo1Button() { rawServo1Flag = true; }
void handleServo2Button() { rawServo2Flag = true; }
void handleModeButton() { buttonModePressed = true; }

// --- HÀM KIỂM TRA UID ---
bool isUIDValid(byte *uid, byte uidSize) {
  for (int i = 0; i < validUIDCount; i++) {
    bool match = true;
    for (byte j = 0; j < uidSize; j++) {
      if (uid[j] != validUID[i][j]) {
        match = false;
        break;
      }
    }
    if (match) return true;
  }
  return false;
}

// --- HIỂN THỊ DHT11 ---
void readAndDisplayDHT() {
  float temp = dht.readTemperature();
  float humi = dht.readHumidity();
  lcd.clear();
  if (!isnan(temp) && !isnan(humi)) {
    lcd.setCursor(0, 0);
    lcd.print("Nhiet: ");
    lcd.print(temp, 1);
    lcd.print((char)223); lcd.print("C");

    lcd.setCursor(0, 1);
    lcd.print("Do am: ");
    lcd.print(humi, 1); lcd.print("%");
  } else {
    lcd.print("Loi cam bien DHT");
  }
}

// --- HIỂN THỊ ADC ---
void readAndDisplayADC() {
  int adc0 = analogRead(PA0);
  int adc1 = analogRead(PA1);
  int adc2 = analogRead(PA2);
  float v0 = adc0 * 3.3 / 4095.0;
  float v1 = adc1 * 3.3 / 4095.0;
  float v2 = adc2 * 3.3 / 4095.0;

  lcd.clear();
  lcd.setCursor(0, 0);
  lcd.print("P0:"); lcd.print(v0, 2); lcd.print("V");

  lcd.setCursor(0, 1);
  lcd.print("P1:"); lcd.print(v1, 2); lcd.print("V ");
  lcd.print("P2:"); lcd.print(v2, 2); lcd.print("V");
}

// --- FADE LED ---
void fadeLEDs() {
  for (int cycle = 0; cycle < 3; cycle++) {
    for (int i = 0; i <= 255; i++) {
      analogWrite(LED1, i); analogWrite(LED2, i);
      analogWrite(LED3, i); analogWrite(LED4, i);
      delay(5);
    }
    for (int i = 255; i >= 0; i--) {
      analogWrite(LED1, i); analogWrite(LED2, i);
      analogWrite(LED3, i); analogWrite(LED4, i);
      delay(5);
    }
  }
  analogWrite(LED1, 0); analogWrite(LED2, 0);
  analogWrite(LED3, 0); analogWrite(LED4, 0);
}

// --- SERVO INFO ---
void showServoInfo(int num, int angle) {
  lcd.clear();
  lcd.setCursor(0, 0);
  lcd.print("Servo"); lcd.print(num);
  lcd.print(" quay ");
  lcd.print(angle); lcd.print((char)223);
}

// --- SETUP ---
void setup() {
  Serial.begin(115200);
  lcd.init(); lcd.backlight(); lcd.clear();
  lcd.print("Dang khoi dong..."); delay(1500); lcd.clear();

  SPI.begin(); rfid.PCD_Init();
  dht.begin();
  analogReadResolution(12);

  // Cấu hình nút nhấn
  pinMode(BUTTON_DHT_PIN, INPUT_PULLUP);
  pinMode(BUTTON_ADC_PIN, INPUT_PULLUP);
  pinMode(BUTTON_LED_PIN, INPUT_PULLUP);
  pinMode(BUTTON_SERVO1_PIN, INPUT_PULLUP);
  pinMode(BUTTON_SERVO2_PIN, INPUT_PULLUP);
  pinMode(BUTTON_MODE_PIN, INPUT_PULLUP);

  attachInterrupt(digitalPinToInterrupt(BUTTON_DHT_PIN), handleButtonDHTPress, FALLING);
  attachInterrupt(digitalPinToInterrupt(BUTTON_ADC_PIN), handleButtonADCPress, FALLING);
  attachInterrupt(digitalPinToInterrupt(BUTTON_LED_PIN), handleButtonLEDTogglePress, FALLING);
  attachInterrupt(digitalPinToInterrupt(BUTTON_SERVO1_PIN), handleServo1Button, FALLING);
  attachInterrupt(digitalPinToInterrupt(BUTTON_SERVO2_PIN), handleServo2Button, FALLING);
  attachInterrupt(digitalPinToInterrupt(BUTTON_MODE_PIN), handleModeButton, FALLING);

  // LED + Servo
  pinMode(LED1, OUTPUT); pinMode(LED2, OUTPUT);
  pinMode(LED3, OUTPUT); pinMode(LED4, OUTPUT);

  servo1.attach(PB8); servo2.attach(PB9);
  servo1.write(angle1); servo2.write(angle2);

  lcd.print("Scan card...");
}

// --- LOOP ---
void loop() {
  unsigned long now = millis();

  // Timeout tự reset về mode 0 (chờ quẹt thẻ)
  if (mode != 0 && (now - lastActivityTime > inactivityTimeout)) {
    mode = 0;
    lcd.clear();
    lcd.print("Scan card...");
  }

  // Xử lý nút đổi chế độ hiển thị RFID/DHT11
  if (buttonModePressed && now - lastModePress > debounceDelay) {
    buttonModePressed = false;
    lastModePress = now;
    displayMode = (displayMode + 1) % 2;
    lcd.clear();
  }

  // Mode 0: chờ quẹt thẻ
  if (mode == 0) {
    if (rfid.PICC_IsNewCardPresent() && rfid.PICC_ReadCardSerial()) {
      lcd.clear(); lcd.setCursor(0, 0); lcd.print("Card UID:");
      lcd.setCursor(0, 1);
      for (byte i = 0; i < rfid.uid.size; i++) {
        if (rfid.uid.uidByte[i] < 0x10) lcd.print("0");
        lcd.print(rfid.uid.uidByte[i], HEX); lcd.print(" ");
      }
      delay(1500);

      if (isUIDValid(rfid.uid.uidByte, rfid.uid.size)) {
        lcd.clear(); lcd.print(">> UID HOP LE <<");
        mode = 1;
        lastActivityTime = now;
      } else {
        lcd.clear(); lcd.print("THE KHONG DUNG!");
        delay(2000);
        lcd.clear(); lcd.print("Scan card...");
      }

      rfid.PICC_HaltA();
      rfid.PCD_StopCrypto1();
    }
    return;  // Không làm gì khác nếu chưa quét thẻ
  }

  // Xử lý các nút nhấn với debounce
  if (buttonDHTPressed && now - lastButtonDHTPress > debounceDelay) {
    buttonDHTPressed = false; lastButtonDHTPress = now;
    mode = 1; lastActivityTime = now;
  }

  if (buttonADCPressed && now - lastButtonADCPress > debounceDelay) {
    buttonADCPressed = false; lastButtonADCPress = now;
    mode = 2; lastActivityTime = now;
  }

  if (buttonLEDTogglePressed && now - lastButtonLEDPress > debounceDelay) {
    buttonLEDTogglePressed = false; lastButtonLEDPress = now;
    ledsOn = !ledsOn;
    lastActivityTime = now;
    if (!ledsOn) fadeLEDs();
  }

  if (rawServo1Flag && now - lastDebounceServo1 > debounceDelay) {
    rawServo1Flag = false; lastDebounceServo1 = now;
    angle1 = (angle1 + 90) % 270;
    if (angle1 > 180) angle1 = 0;
    servo1.write(angle1);
    mode = 3;
    showServoInfo(1, angle1);
    lastActivityTime = now;
  }

  if (rawServo2Flag && now - lastDebounceServo2 > debounceDelay) {
    rawServo2Flag = false; lastDebounceServo2 = now;
    angle2 = (angle2 + 90) % 270;
    if (angle2 > 180) angle2 = 0;
    servo2.write(angle2);
    mode = 4;
    showServoInfo(2, angle2);
    lastActivityTime = now;
  }

  // Chế độ hiển thị chính theo mode
  switch (mode) {
    case 1: // DHT11
      readAndDisplayDHT();
      delay(3000);
      break;

    case 2: // ADC
      readAndDisplayADC();
      delay(1000);
      break;

    case 3: case 4: // Servo đã hiển thị
      // Không làm gì thêm, giữ màn hình
      break;
  }

  // Nếu LED bật thì điều chỉnh độ sáng theo biến trở PA0
  if (ledsOn) {
    int adcVal = analogRead(PA0);
    int brightness = map(adcVal, 0, 4095, 0, 255);
    analogWrite(LED1, brightness);
    analogWrite(LED2, brightness);
    analogWrite(LED3, brightness);
    analogWrite(LED4, brightness);
  }
  // Nếu đang ở mode 1 (DHT11) hoặc 0 (chờ thẻ), hiển thị thêm thông tin theo displayMode
  if (mode == 1 || mode == 0) {
    if (displayMode == 0);
  }
}
