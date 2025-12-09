#include "Wire.h"
#include "I2Cdev.h"
#include "MPU6050_6Axis_MotionApps20.h"

#include <WiFi.h>
#include <PubSubClient.h>

// ----------------------
// CONFIGURACIÓN WIFI + MQTT
// ----------------------
const char* ssid = "TU_WIFI";
const char* password = "TU_PASS";

const char* mqtt_server = "c178ec237d6346ae962b54e2b3bc490d.s1.eu.hivemq.cloud";
const int mqtt_port = 8883;  // TLS
const char* mqtt_user = "TU_USER";
const char* mqtt_pass = "TU_PASS";

WiFiClientSecure espClient;
PubSubClient client(espClient);


// ----------------------
// MPU6050
// ----------------------
MPU6050 mpu;

bool dmpReady = false;
uint8_t devStatus;
uint16_t packetSize;
uint8_t fifoBuffer[64];

Quaternion q;
VectorFloat gravity;
float ypr[3];


// ----------------------
// WIFI + MQTT
// ----------------------
void setupWifi() {
  Serial.print("Conectando a WiFi...");
  WiFi.begin(ssid, password);

  while (WiFi.status() != WL_CONNECTED) {
    delay(300);
    Serial.print(".");
  }
  Serial.println(" conectado!");

  espClient.setInsecure();  
  client.setServer(mqtt_server, mqtt_port);
}

void reconnect() {
  while (!client.connected()) {
    Serial.print("Conectando MQTT... ");

    if (client.connect("ESP32Client", mqtt_user, mqtt_pass)) {
      Serial.println("Conectado MQTT.");
    } else {
      Serial.print("Error: ");
      Serial.println(client.state());
      delay(1500);
    }
  }
}


// ----------------------
// SETUP PRINCIPAL
// ----------------------
void setup() {
  Serial.begin(115200);
  Wire.begin();
  Wire.setClock(400000);

  setupWifi();

  Serial.println("Iniciando MPU6050...");
  mpu.initialize();

  if (!mpu.testConnection()) {
    Serial.println("Error conectando a MPU!");
    while (1);
  }

  devStatus = mpu.dmpInitialize();

  mpu.setXAccelOffset(-425);
  mpu.setYAccelOffset(635);
  mpu.setZAccelOffset(15);
  mpu.setXGyroOffset(-8);
  mpu.setYGyroOffset(-3);
  mpu.setZGyroOffset(14);

  if (devStatus == 0) {
    mpu.CalibrateAccel(6);
    mpu.CalibrateGyro(6);
    mpu.setDMPEnabled(true);
    dmpReady = true;
    packetSize = mpu.dmpGetFIFOPacketSize();
    Serial.println("MPU listo.");
  } else {
    Serial.println("Fallo al iniciar DMP.");
  }
}


// ----------------------
// LOOP
// ----------------------
void loop() {
  if (!client.connected()) reconnect();
  client.loop();

  if (!dmpReady) return;

  if (mpu.dmpGetCurrentFIFOPacket(fifoBuffer)) {
    
    // Obtener orientación
    mpu.dmpGetQuaternion(&q, fifoBuffer);
    mpu.dmpGetGravity(&gravity, &q);
    mpu.dmpGetYawPitchRoll(ypr, &q, &gravity);

    float yaw   = ypr[0] * 180 / M_PI;
    float pitch = ypr[1] * 180 / M_PI;
    float roll  = ypr[2] * 180 / M_PI;

    Serial.print("Roll: ");
    Serial.println(roll);

    // -----------------------------
    // 🎯 Asignar IMU a TODAS LAS ARTICULACIONES
    // -----------------------------
    float angle = roll; // <-- si quieres usar pitch o yaw cámbialo

    // JSON FINAL
    String payload = "{";
    payload += "\"leftHand\":{"
               "\"active\":true,"
               "\"angles\":{"
               "\"thumb1\":" + String(angle) + ","
               "\"thumb2\":" + String(angle) + ","
               "\"thumb3\":" + String(angle) + ","
               "\"finger1\":" + String(angle) + ","
               "\"finger2\":" + String(angle) + ","
               "\"finger3\":" + String(angle) +
               "},"
               "\"effort\":50"
               "},";

    payload += "\"rightHand\":{"
               "\"active\":false,"
               "\"angles\":{"
               "\"thumb1\":0,"
               "\"thumb2\":0,"
               "\"thumb3\":0,"
               "\"finger1\":0,"
               "\"finger2\":0,"
               "\"finger3\":0"
               "},"
               "\"effort\":0"
               "},";

    payload += "\"timestamp\":\"" + String(millis()) + "\"}";

    // Enviar MQTT
    client.publish("sensor/data", payload.c_str());
  }
}
