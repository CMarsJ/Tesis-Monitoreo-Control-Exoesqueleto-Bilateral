#include <WiFi.h>
#include <WiFiClientSecure.h>
#include <PubSubClient.h>
#include "Wire.h"
#include "I2Cdev.h"
#include "MPU6050_6Axis_MotionApps20.h"
//#include "BluetoothSerial.h"

// -----------------------------------------------------------------------------
// WIFI
// -----------------------------------------------------------------------------
const char* ssid     = "naticadeleche";
const char* password = "ringo316";


// -----------------------------------------------------------------------------
// Bluetooth
// -----------------------------------------------------------------------------
//BluetoothSerial SerialBT;

// -----------------------------------------------------------------------------
// MQTT (HiveMQ)
// -----------------------------------------------------------------------------
const char* mqtt_server = "7e8350d563654f49b9e95c47ac4bbb21.s1.eu.hivemq.cloud";
const int   mqtt_port   = 8883;
const char* mqtt_user   = "ESP32";
const char* mqtt_pass   = "Nosemeolvida1";

const char* TOPIC_CONTROL = "esp32/control";
const char* TOPIC_DATA    = "esp32/data";

// -----------------------------------------------------------------------------
// CERTIFICADO TLS
// -----------------------------------------------------------------------------
const char* root_ca = R"EOF(
-----BEGIN CERTIFICATE-----
MIIFazCCA1OgAwIBAgIRAIIQz7DSQONZRGPgu2OCiwAwDQYJKoZIhvcNAQELBQAw
TzELMAkGA1UEBhMCVVMxKTAnBgNVBAoTIEludGVybmV0IFNlY3VyaXR5IFJlc2Vh
cmNoIEdyb3VwMRUwEwYDVQQDEwxJU1JHIFJvb3QgWDEwHhcNMTUwNjA0MTEwNDM4
WhcNMzUwNjA0MTEwNDM4WjBPMQswCQYDVQQGEwJVUzEpMCcGA1UEChMgSW50ZXJu
ZXQgU2VjdXJpdHkgUmVzZWFyY2ggR3JvdXAxFTATBgNVBAMTDElTUkcgUm9vdCBY
MTCCAiIwDQYJKoZIhvcNAQEBBQADggIPADCCAgoCggIBAK3oJHP0FDfzm54rVygc
h77ct984kIxuPOZXoHj3dcKi/vVqbvYATyjb3miGbESTtrFj/RQSa78f0uoxmyF+
0TM8ukj13Xnfs7j/EvEhmkvBioZxaUpmZmyPfjxwv60pIgbz5MDmgK7iS4+3mX6U
A5/TR5d8mUgjU+g4rk8Kb4Mu0UlXjIB0ttov0DiNewNwIRt18jA8+o+u3dpjq+sW
T8KOEUt+zwvo/7V3LvSye0rgTBIlDHCNAymg4VMk7BPZ7hm/ELNKjD+Jo2FR3qyH
B5T0Y3HsLuJvW5iB4YlcNHlsdu87kGJ55tukmi8mxdAQ4Q7e2RCOFvu396j3x+UC
B5iPNgiV5+I3lg02dZ77DnKxHZu8A/lJBdiB3QW0KtZB6awBdpUKD9jf1b0SHzUv
KBds0pjBqAlkd25HN7rOrFleaJ1/ctaJxQZBKT5ZPt0m9STJEadao0xAH0ahmbWn
OlFuhjuefXKnEgV4We0+UXgVCwOPjdAvBbI+e0ocS3MFEvzG6uBQE3xDk3SzynTn
jh8BCNAw1FtxNrQHusEwMFxIt4I7mKZ9YIqioymCzLq9gwQbooMDQaHWBfEbwrbw
qHyGO0aoSCqI3Haadr8faqU9GY/rOPNk3sgrDQoo//fb4hVC1CLQJ13hef4Y53CI
rU7m2Ys6xt0nUW7/vGT1M0NPAgMBAAGjQjBAMA4GA1UdDwEB/wQEAwIBBjAPBgNV
HRMBAf8EBTADAQH/MB0GA1UdDgQWBBR5tFnme7bl5AFzgAiIyBpY9umbbjANBgkq
hkiG9w0BAQsFAAOCAgEAVR9YqbyyqFDQDLHYGmkgJykIrGF1XIpu+ILlaS/V9lZL
ubhzEFnTIZd+50xx+7LSYK05qAvqFyFWhfFQDlnrzuBZ6brJFe+GnY+EgPbk6ZGQ
3BebYhtF8GaV0nxvwuo77x/Py9auJ/GpsMiu/X1+mvoiBOv/2X/qkSsisRcOj/KK
NFtY2PwByVS5uCbMiogziUwthDyC3+6WVwW6LLv3xLfHTjuCvjHIInNzktHCgKQ5
ORAzI4JMPJ+GslWYHb4phowim57iaztXOoJwTdwJx4nLCgdNbOhdjsnvzqvHu7Ur
TkXWStAmzOVyyghqpZXjFaH3pO3JLF+l+/+sKAIuvtd7u+Nxe5AW0wdeRlN8NwdC
jNPElpzVmbUq4JUagEiuTDkHzsxHpFKVK7q4+63SM1N95R1NbdWhscdCb+ZAJzVc
oyi3B43njTOQ5yOf+1CceWxG1bQVs5ZufpsMljq4Ui0/1lvh+wjChP4kqKOJ2qxq
4RgqsahDYVvTH9w7jXbyLeiNdd8XM2w9U/t7y0Ff/9yi0GE44Za4rF2LN9d11TPA
mRGunUHBcnWEvgJBQl9nJEiU0Zsnvgc/ubhPgXRR4Xq37Z0j4r7g1SgEEzwxA57d
emyPxgcYxn/eR44/KJ4EBs+lVDR3veyJm+kXQ99b21/+jh5Xos1AnX5iItreGCc=
-----END CERTIFICATE-----
)EOF";

// -----------------------------------------------------------------------------
// OBJETOS MQTT
// -----------------------------------------------------------------------------
WiFiClientSecure wifiClient;
PubSubClient client(wifiClient);

bool enviarDatos = false;

// -----------------------------------------------------------------------------
// IMUs
// -----------------------------------------------------------------------------
MPU6050 mpuHand(0x68);
MPU6050 mpuFinger(0x69);

bool dmpReadyHand = false, dmpReadyFinger = false;
uint8_t devStatusHand, devStatusFinger;
uint16_t packetSizeHand, packetSizeFinger;
uint8_t fifoBufferHand[64], fifoBufferFinger[64];

Quaternion qHand, qFinger;
VectorFloat gravityHand, gravityFinger;
float yprHand[3], yprFinger[3];

// -----------------------------------------------------------------------------
// MQTT CALLBACK
// -----------------------------------------------------------------------------
void mqttCallback(char* topic, byte* payload, unsigned int length) {
  String msg = "";
  for (int i = 0; i < length; i++) msg += (char)payload[i];

  if (msg == "start") enviarDatos = true;
  if (msg == "stop")  enviarDatos = false;

  Serial.println("Control recibido: " + msg);
}

// -----------------------------------------------------------------------------
// WIFI
// -----------------------------------------------------------------------------
void conectarWiFi() {
  WiFi.begin(ssid, password);
  Serial.print("Conectando WiFi");
  while (WiFi.status() != WL_CONNECTED) {
    delay(300);
    Serial.print(".");
  }
  Serial.println("\nWiFi conectado");
}

// -----------------------------------------------------------------------------
// MQTT
// -----------------------------------------------------------------------------
void conectarMQTT() {
  while (!client.connected()) {
    Serial.print("Conectando MQTT...");
    if (client.connect("ESP32_IMU", mqtt_user, mqtt_pass)) {
      Serial.println("OK");
      client.subscribe(TOPIC_CONTROL);
    } else {
      Serial.println("Error MQTT");
      delay(2000);
    }
  }
}

// -----------------------------------------------------------------------------
// SETUP
// -----------------------------------------------------------------------------
void setup() {
  Serial.begin(115200);
  delay(1000);

  Wire.begin();
  Wire.setClock(200000);

  conectarWiFi();

  wifiClient.setCACert(root_ca);
  client.setServer(mqtt_server, mqtt_port);
  client.setCallback(mqttCallback);
  conectarMQTT();

  // --- IMU MANO ---
  mpuHand.initialize();
  if (!mpuHand.testConnection()) {
    Serial.println("Error IMU mano");
    while (1);
  }

  devStatusHand = mpuHand.dmpInitialize();
  if (devStatusHand == 0) {
    mpuHand.setDMPEnabled(true);
    dmpReadyHand = true;
    packetSizeHand = mpuHand.dmpGetFIFOPacketSize();
  }

  // --- IMU DEDO ---
  mpuFinger.initialize();
  if (!mpuFinger.testConnection()) {
    Serial.println("Error IMU dedo");
    while (1);
  }

  devStatusFinger = mpuFinger.dmpInitialize();
  if (devStatusFinger == 0) {
    mpuFinger.setDMPEnabled(true);
    dmpReadyFinger = true;
    packetSizeFinger = mpuFinger.dmpGetFIFOPacketSize();
  }

  Serial.println("Sistema IMU + MQTT listo");

  //Serial.begin(115200);
  //SerialBT.begin("ESP32_B");
  //SerialBT.connect("ESP32_A");
}

// -----------------------------------------------------------------------------
// LOOP
// -----------------------------------------------------------------------------
void loop() {
  if (!client.connected()) conectarMQTT();
  client.loop();

  if (!enviarDatos) return;
  if (!dmpReadyHand || !dmpReadyFinger) return;
  uint16_t fifoCountHand = mpuHand.getFIFOCount();
  uint16_t fifoCountFinger = mpuFinger.getFIFOCount();

  if (fifoCountHand == 1024) {
    Serial.println("⚠️ FIFO overflow MANO, reseteando");
    mpuHand.resetFIFO();
  }

  if (fifoCountFinger == 1024) {
    Serial.println("⚠️ FIFO overflow DEDO, reseteando");
    mpuFinger.resetFIFO();
  }

  if (mpuHand.dmpGetCurrentFIFOPacket(fifoBufferHand) &&
      mpuFinger.dmpGetCurrentFIFOPacket(fifoBufferFinger)) {

    // --- Orientación ---
    mpuHand.dmpGetQuaternion(&qHand, fifoBufferHand);
    mpuFinger.dmpGetQuaternion(&qFinger, fifoBufferFinger);
    mpuHand.dmpGetGravity(&gravityHand, &qHand);
    mpuFinger.dmpGetGravity(&gravityFinger, &qFinger);
    mpuHand.dmpGetYawPitchRoll(yprHand, &qHand, &gravityHand);
    mpuFinger.dmpGetYawPitchRoll(yprFinger, &qFinger, &gravityFinger);

    float pitchHand   = yprHand[1]   * 180 / M_PI;
    float pitchFinger = yprFinger[1] * 180 / M_PI;

    float relPitch = pitchFinger - pitchHand;

    int ang1 = constrain((int)abs(relPitch), 0, 90);
    int ang2 = ang1;
    int ang3 = ang1;
    int ang4 = ang1;
    //SerialBT.printf("%d,%d\n", ang1, ang2);
    //if (SerialBT.available()) {
    //  int ang3 = SerialBT.parseInt();
    //  int ang4 = SerialBT.parseInt();
    //}
    // --- JSON ---
    char json[256];
    snprintf(json, sizeof(json),
      "{"
      "\"leftHand\":{\"active\":true,\"mcp_finger\":%d,\"mcp_thumb\":%d,\"effort\":0.8},"
      "\"rightHand\":{\"active\":true,\"mcp_finger\":%d,\"mcp_thumb\":%d,\"effort\":0.6},"
      "\"timestamp\":\"%lu\""
      "}",
      ang3, ang4,ang1, ang2, millis()
      //ang1, ang2, millis()
    );
    Serial.println(constrain((int)abs(relPitch), 0, 180));
    client.publish(TOPIC_DATA, json);

    Serial.println(json);
    delay(300);
  }
}
