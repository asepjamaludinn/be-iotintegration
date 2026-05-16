#include <ESP32Servo.h>
#include <Wire.h>
#include <LiquidCrystal_I2C.h>
#include <WiFi.h>
#include <WiFiClientSecure.h>
#include <PubSubClient.h>
#include <ArduinoJson.h>

const char* ssid = "MELATi";                
const char* password = "02051986";        

const char* mqtt_server = "d0c3311488564135a4a39fd7e74fcd28.s1.eu.hivemq.cloud"; 
const int mqtt_port = 8883;
const char* mqtt_user = "jemuran_miot";    
const char* mqtt_pass = "Jemuran123!";    

const char* device_id = "SN-1010"; 
String control_topic = String("jemuran/control/") + device_id;

#define PIN_HUJAN 5    // Analog 
#define PIN_LDR 6      // Digital 
#define PIN_PIR 16     // Digital 
#define PIN_SERVO 15   // PWM 
#define PIN_BUZZER 17  // Output Buzzer 

#define I2C_SDA 21
#define I2C_SCL 20

Servo servoJemuran;
String posisiSaatIni = "MASUK";
bool nightMode = false; 
unsigned long lastMsgTime = 0;

bool isAutoMode = true;

LiquidCrystal_I2C lcd(0x27, 16, 2);
WiFiClientSecure espClient;
PubSubClient client(espClient);

void gerakkanJemuran(String perintah) {
  if (perintah == "KELUAR" && posisiSaatIni != "KELUAR") {
    Serial.println(">>> AKSI: MENGELUARKAN JEMURAN (JEMUR) <<<");
    servoJemuran.write(90); 
    posisiSaatIni = "KELUAR";
  } 
  else if (perintah == "MASUK" && posisiSaatIni != "MASUK") {
    Serial.println(">>> AKSI: MENARIK JEMURAN (TEDUH) <<<");
    servoJemuran.write(0);  
    posisiSaatIni = "MASUK";
  }
}

void bunyikanAlarm() {
  Serial.println("!!! PERINGATAN: ADA PERGERAKAN DETECTED !!!");
  lcd.setCursor(0, 1);
  lcd.print("!!! AWAS MALING !!!");
  for(int i = 0; i < 3; i++) {
    digitalWrite(PIN_BUZZER, HIGH);
    delay(100);
    digitalWrite(PIN_BUZZER, LOW);
    delay(100);
  }
}

void updateLCD(String cuaca, String statusKeamanan) {
  lcd.setCursor(0, 0);
  lcd.print("Cuaca: ");
  lcd.print(cuaca);
  lcd.print("      "); 
  
  lcd.setCursor(0, 1);
  
  if (isAutoMode) {
    lcd.print("[A]"); 
  } else {
    lcd.print("[M]");
  }
  lcd.print(posisiSaatIni);
  lcd.print(" | ");
  lcd.print(statusKeamanan);
  lcd.print("       ");
}

void setup_wifi() {
  delay(10);
  Serial.println();
  Serial.print("Menghubungkan ke WiFi: ");
  Serial.println(ssid);
  
  lcd.clear();
  lcd.print("Konek WiFi...");

  WiFi.begin(ssid, password);
  while (WiFi.status() != WL_CONNECTED) {
    delay(500);
    Serial.print(".");
  }
  Serial.println("\nWiFi Terhubung!");
  lcd.clear();
  lcd.print("WiFi Connected!");
  delay(1000);
}

void callback(char* topic, byte* payload, unsigned int length) {
  String messageTemp;
  for (int i = 0; i < length; i++) {
    messageTemp += (char)payload[i];
  }
  
  Serial.print("Pesan masuk dari Web: ");
  Serial.println(messageTemp);

  StaticJsonDocument<256> doc;
  DeserializationError error = deserializeJson(doc, messageTemp);
  
  if (!error) {
    String action = doc["action"];
    
    if (action == "AUTO_ON") {
      isAutoMode = true;
      Serial.println(">>> MODE: OTOMATIS AKTIF (Sensor Mengontrol)");
    } 
    else if (action == "AUTO_OFF") {
      isAutoMode = false;
      Serial.println(">>> MODE: MANUAL AKTIF (Menunggu Tombol Web)");
    }

    else if (!isAutoMode && (action == "MASUK" || action == "KELUAR")) {
      gerakkanJemuran(action);
      Serial.println(">>> Perintah Manual Dieksekusi: " + action);
    }
    else if (isAutoMode && (action == "MASUK" || action == "KELUAR")) {
      Serial.println(">>> Perintah Diabaikan! Matikan mode Auto terlebih dahulu.");
    }
    
    else if (action == "NIGHT_ON") {
      nightMode = true;
      Serial.println("Mode Malam: AKTIF");
    } 
    else if (action == "NIGHT_OFF") {
      nightMode = false;
      Serial.println("Mode Malam: NONAKTIF");
    }
  }
}

void reconnect() {
  while (!client.connected()) {
    Serial.print("Menghubungkan ke MQTT... ");
    lcd.setCursor(0, 1);
    lcd.print("Konek MQTT...   ");
    
    String clientId = "ESP32-Jemuran-" + String(random(0xffff), HEX);
    if (client.connect(clientId.c_str(), mqtt_user, mqtt_pass)) {
      Serial.println("Berhasil!");
      client.subscribe(control_topic.c_str());
      lcd.setCursor(0, 1);
      lcd.print("MQTT Connected! ");
      delay(1000);
    } else {
      Serial.print("Gagal, error code=");
      Serial.println(client.state());
      delay(5000);
    }
  }
}

void setup() {
  Serial.begin(115200);
  
  pinMode(PIN_HUJAN, INPUT);
  pinMode(PIN_LDR, INPUT);
  pinMode(PIN_PIR, INPUT);
  pinMode(PIN_BUZZER, OUTPUT);
  digitalWrite(PIN_BUZZER, LOW); 

  Wire.begin(I2C_SDA, I2C_SCL);
  lcd.init();       
  lcd.backlight();

  servoJemuran.setPeriodHertz(50); 
  servoJemuran.attach(PIN_SERVO, 500, 2400); 
  gerakkanJemuran("MASUK"); 

  setup_wifi();
  espClient.setInsecure(); 
  client.setServer(mqtt_server, mqtt_port);
  client.setCallback(callback);
}

void loop() {
  if (!client.connected()) {
    reconnect();
  }
  client.loop();

  unsigned long now = millis();

  if (now - lastMsgTime > 3000) {
    lastMsgTime = now;

    int nilaiHujan = analogRead(PIN_HUJAN);
    int nilaiLDR = digitalRead(PIN_LDR); 
    int statusPIR = digitalRead(PIN_PIR);

    String infoCuaca = "";
    String infoAman = "Aman";

    if (nightMode && statusPIR == HIGH) {
      infoAman = "ADA ORANG!";
      bunyikanAlarm();
    } else if (!nightMode && statusPIR == HIGH) {
      infoAman = "Gerakan"; 
    }

    if (nilaiHujan < 2500) {
      infoCuaca = "Hujan";
    } else if (nilaiLDR == LOW) { 
      infoCuaca = "Cerah";
    } else {
      infoCuaca = "Gelap";
    }

    if (isAutoMode) {
      if (infoCuaca == "Hujan") {
        gerakkanJemuran("MASUK");
      } else if (infoCuaca == "Cerah") {
        gerakkanJemuran("KELUAR");
      } else if (infoCuaca == "Gelap") {
        gerakkanJemuran("MASUK");
      }
    }

    updateLCD(infoCuaca, infoAman);

    StaticJsonDocument<256> doc;
    doc["deviceId"] = device_id; 
    doc["cuaca"] = infoCuaca;
    doc["keamanan"] = infoAman;
    doc["hujanADC"] = nilaiHujan;
    doc["ldrADC"] = nilaiLDR;
    doc["pirStatus"] = statusPIR;
    doc["posisiJemuran"] = posisiSaatIni;
    doc["isAutoMode"] = isAutoMode;

    char jsonBuffer[256];
    serializeJson(doc, jsonBuffer);

    Serial.print("Mengirim ke Server: ");
    Serial.println(jsonBuffer);
    
    // Publish data sensor
    client.publish("jemuran/sensor", jsonBuffer);
  }
}