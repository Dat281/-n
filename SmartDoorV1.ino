/************************************************************
 * SMART DOOR SYSTEM - FIXED VERSION
 ************************************************************/

#define BLYNK_TEMPLATE_ID "TMPL66jzMzU66"
#define BLYNK_TEMPLATE_NAME "SmartDoor"
#define BLYNK_AUTH_TOKEN "VFJ-DQTxTOVLqo247vKWhEaluQe0E1_A"

#define BLYNK_PRINT Serial

#include <WiFi.h>
#include <BlynkSimpleEsp32.h>
#include <SPI.h>
#include <MFRC522.h>
#include <Wire.h>
#include <LiquidCrystal_I2C.h>
#include <Keypad.h>
#include <ESP32Servo.h>
#include <PubSubClient.h>
#include <Preferences.h>

Preferences preferences;

/**************** WIFI ****************/
char ssid[] = "Xiaomi12T";
char pass[] = "Dat2812003";

/**************** MQTT ****************/
const char* mqtt_server = "10.113.162.130";

WiFiClient espClient;
PubSubClient client(espClient);

/**************** LCD ****************/
LiquidCrystal_I2C lcd(0x27, 16, 2);

/**************** RFID ****************/
#define SS_PIN    5
#define RST_PIN   4
MFRC522 rfid(SS_PIN, RST_PIN);

/**************** SERVO ****************/
#define SERVO_PIN 13
Servo doorServo;

/**************** PASSWORD ****************/
String password = "2365";
String inputPassword = "";

/**************** RFID UID ****************/
String validUID = "F3 5E FC B6";

/**************** KEYPAD ****************/
const byte ROWS = 4;
const byte COLS = 4;

char keys[ROWS][COLS] = {
  {'1', '2', '3', 'A'},
  {'4', '5', '6', 'B'},
  {'7', '8', '9', 'C'},
  {'*', '0', '#', 'D'}
};

byte rowPins[ROWS] = {17, 32, 33, 25};
byte colPins[COLS] = {26, 27, 14, 16};

Keypad keypad = Keypad(makeKeymap(keys), rowPins, colPins, ROWS, COLS);

/**************** DOOR STATUS ****************/
bool doorOpen = false;

/************************************************************
 * OPEN DOOR
 ************************************************************/
void openDoor() {
  Serial.println("================================");
  Serial.println("[DOOR] OPEN COMMAND");
  Serial.println("[SERVO] MOVE TO 180");
  Serial.println("================================");

  doorServo.write(180);
  doorOpen = true;

  if (client.connected()) {
    client.publish("smartlock/door_status", "OPEN");
  }

  lcd.clear();
  lcd.setCursor(0, 0);
  lcd.print("Door OPEN");

  Serial.println("[LCD] Door OPEN");

  Blynk.virtualWrite(V0, 1);
  Blynk.virtualWrite(V1, 1);
  Serial.println("[BLYNK] V0=1 V1=1");
}

/************************************************************
 * CLOSE DOOR
 ************************************************************/
void closeDoor() {
  Serial.println("================================");
  Serial.println("[DOOR] CLOSE COMMAND");
  Serial.println("[SERVO] MOVE TO 120");
  Serial.println("================================");

  doorServo.write(120);
  doorOpen = false;

  if (client.connected()) {
    client.publish("smartlock/door_status", "CLOSED");
  }

  lcd.clear();
  lcd.setCursor(0, 0);
  lcd.print("Door CLOSED");

  Serial.println("[LCD] Door CLOSED");

  Blynk.virtualWrite(V0, 0);
  Blynk.virtualWrite(V1, 0);
  Serial.println("[BLYNK] V0=0 V1=0");
}

/************************************************************
 * BLYNK CONTROL
 ************************************************************/
BLYNK_WRITE(V0) {
  int value = param.asInt();
  Serial.println("================================");
  Serial.print("[BLYNK] RECEIVE V0 = ");
  Serial.println(value);
  Serial.println("================================");

  if (value == 1) {
    openDoor();
  } else {
    closeDoor();
  }
}

/************************************************************
 * LOG & MQTT CONNECTION
 ************************************************************/
void sendLog(String msg) {
  Serial.println(msg);
  if (client.connected()) {
    client.publish("door/log", msg.c_str());
  }
}

void reconnectMQTT() {
  // Thay thế vòng lặp 'while' bằng 'if' để KHÔNG BỊ KẸT CODE khi mất kết nối MQTT Broker
  if (!client.connected()) {
    Serial.print("[MQTT] Attempting connection...");
    if (client.connect("ESP32Client")) {
      Serial.println("connected");
      client.subscribe("smartlock/control");
      client.subscribe("smartlock/password");
      client.subscribe("smartlock/change_password");
    } else {
      Serial.print("failed, rc=");
      Serial.print(client.state());
      Serial.println(" try again in next loop");
    }
  }
}

void callback(char* topic, byte* payload, unsigned int length)
{
  String message = "";

  for (int i = 0; i < length; i++)
  {
    message += (char)payload[i];
  }

  String topicStr = String(topic);

  Serial.print("[MQTT] Topic: ");
  Serial.println(topicStr);

  Serial.print("[MQTT] Message: ");
  Serial.println(message);

  // Điều khiển cửa
  if (topicStr == "smartlock/control")
  {
    if (message == "OPEN") openDoor();
    if (message == "CLOSE") closeDoor();
  }

  // Mật khẩu từ WinForm
  if (topicStr == "smartlock/password"){
  if (message == password)
  {
    sendLog("[WINFORM] PASSWORD CORRECT");

    client.publish(
      "smartlock/password_result",
      "CORRECT");

    openDoor();

    delay(5000);

    closeDoor();
  }
  else
  {
    sendLog("[WINFORM] PASSWORD WRONG");

    client.publish(
      "smartlock/password_result",
      "WRONG");
  }
}

if (topicStr == "smartlock/change_password")
{
  int separator = message.indexOf('|');

  if (separator > 0)
  {
    String oldPass = message.substring(0, separator);
    String newPass = message.substring(separator + 1);

    if (oldPass == password)
    {
      password = newPass;

      preferences.putString(
        "password",
        password);

      sendLog("[PASSWORD] CHANGED SUCCESS");

      client.publish(
        "smartlock/change_password_result",
        "CHANGE_OK");
    }
    else
    {
      sendLog("[PASSWORD] WRONG OLD PASSWORD");

      client.publish(
        "smartlock/change_password_result",
        "WRONG_OLD_PASSWORD");
    }
  }
}
}

 //RFID & KEYPAD CHECK
void checkRFID() {
  if (!rfid.PICC_IsNewCardPresent()) return;
  Serial.println("[RFID] CARD DETECTED");

  if (!rfid.PICC_ReadCardSerial()) {
    Serial.println("[RFID] READ FAILED");
    return;
  }

  String tag = "";
  for (byte i = 0; i < rfid.uid.size; i++) {
    if (rfid.uid.uidByte[i] < 0x10) tag += "0";
    tag += String(rfid.uid.uidByte[i], HEX);
    if (i != rfid.uid.size - 1) tag += " ";
  }
  tag.toUpperCase();
  Serial.print("[RFID] UID = ");
  Serial.println(tag);

  lcd.clear();
  if (tag == validUID) {
    Serial.println("[RFID] ACCESS GRANTED");
    lcd.setCursor(0, 0);
    lcd.print("RFID ACCEPT");
    openDoor();
    delay(5000);
    closeDoor();
  } else {
    Serial.println("[RFID] ACCESS DENIED");
    sendLog("[RFID] ACCESS DENIED");
    lcd.setCursor(0, 0);
    lcd.print("RFID DENIED");
    delay(2000);
    lcd.clear();
    lcd.print("Enter Password");
  }
  rfid.PICC_HaltA();
}

void checkKeypad() {
  char key = keypad.getKey();
  if (key) {
    Serial.print("[KEYPAD] KEY = ");
    Serial.println(key);

    if (key == 'D') {
      inputPassword = "";
      lcd.clear();
      lcd.print("Cleared");
      delay(1000);
      lcd.clear();
      lcd.print("Enter Password");
      return;
    }

    if (key == '#') {
      lcd.clear();
      if (inputPassword == password) {
        lcd.print("Correct Pass");
        openDoor();
        delay(5000);
        closeDoor();
      } else {
        sendLog("[PASSWORD] WRONG");
        lcd.print("Wrong Pass");
        delay(2000);
      }
      inputPassword = "";
      lcd.clear();
      lcd.print("Enter Password");
      return;
    }

    inputPassword += key;
    lcd.setCursor(0, 1);
    for (int i = 0; i < inputPassword.length(); i++) {
      lcd.print("*");
    }
  }
}

/************************************************************
 * SETUP
 ************************************************************/
void setup() {
  Serial.begin(115200);
  preferences.begin("doorlock", false);

  password = preferences.getString(
  "password",
  "2365");
  sendLog("[PASSWORD] CURRENT = " + password);
  Serial.println("========== PASSWORD ==========");
  Serial.print("Current Password = ");
  Serial.println(password);
  Serial.println("==============================");
  Serial.println("\n================================");
  Serial.println(" SMART DOOR SYSTEM STARTING ");
  Serial.println("================================");

  /******** LCD ********/
  Wire.begin(21, 22);
  lcd.init();
  lcd.backlight();
  lcd.setCursor(0, 0);
  lcd.print("Smart Door");

  /******** WIFI ********/
  Serial.println("[WIFI] CONNECTING...");
  WiFi.begin(ssid, pass);
  lcd.setCursor(0, 1);
  lcd.print("Connecting...");

  while (WiFi.status() != WL_CONNECTED) {
    delay(500);
    Serial.print(".");
  }
  Serial.println("\n[WIFI] CONNECTED");
  lcd.clear();
  lcd.print("WiFi Connected");

  /******** BLYNK ********/
  Serial.println("[BLYNK] CONNECTING...");
  // Khởi tạo cấu hình Blynk dựa trên kết nối WiFi hiện có
  Blynk.config(BLYNK_AUTH_TOKEN);
  Blynk.connect();
  Serial.println("[BLYNK] READY");

  /******** MQTT ********/
  client.setServer(mqtt_server, 1883);
  client.setCallback(callback);

  /******** RFID & SERVO ********/
  SPI.begin();
  rfid.PCD_Init();
  doorServo.attach(SERVO_PIN);
  doorServo.write(120); // Đóng cửa mặc định khi khởi động

  lcd.clear();
  lcd.print("Enter Password");
}

/************************************************************
 * LOOP (Bổ sung phần xử lý vòng lặp bị thiếu)
 ************************************************************/
void loop() {
  Blynk.run();
  
  if (!client.connected()) {
    reconnectMQTT();
  }
  client.loop();

  checkRFID();
  checkKeypad();
}