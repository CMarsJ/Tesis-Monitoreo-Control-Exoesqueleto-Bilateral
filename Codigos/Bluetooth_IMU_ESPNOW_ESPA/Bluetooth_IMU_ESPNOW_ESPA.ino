#define CORE_DEBUG_LEVEL 0
#define CONFIG_ESP32_WIFI_NVS_ENABLED 0

#include <WiFi.h>
#include <esp_now.h>
#include <BLEDevice.h>
#include <BLEServer.h>
#include <BLEUtils.h>
#include <BLE2902.h>
#include "Wire.h"
#include "I2Cdev.h"
#include "MPU6050_6Axis_MotionApps20.h"

// -----------------------------------------------------------------------------
// UUIDs BLE
#define SERVICE_UUID        "12345678-1234-1234-1234-123456789abc"
#define DATA_UUID           "12345678-1234-1234-1234-123456789ab1"
#define CONTROL_UUID        "12345678-1234-1234-1234-123456789ab2"
#define EMERGENCY_UUID      "12345678-1234-1234-1234-123456789ab3"

// -----------------------------------------------------------------------------
// Objetos BLE
BLECharacteristic *dataChar;
BLECharacteristic *emergencyChar;

// -----------------------------------------------------------------------------
// Estados
volatile bool enviarDatos = false;
volatile bool emergencia  = false;
volatile bool startPendiente = false;

// -----------------------------------------------------------------------------
// Botón emergencia
#define PIN_EMERGENCY 15

// -----------------------------------------------------------------------------
// IMUs
MPU6050 mpuHand(0x68);
MPU6050 mpuFinger(0x69);

bool dmpReadyHand = false, dmpReadyFinger = false;
uint16_t packetSizeHand, packetSizeFinger;
uint8_t fifoBufferHand[64], fifoBufferFinger[64];

Quaternion qHand, qFinger;
VectorFloat gravityHand, gravityFinger;
float yprHand[3], yprFinger[3];

// -----------------------------------------------------------------------------
// CALLBACK CONTROL (START / STOP / EMERGENCY)
class ControlCallback : public BLECharacteristicCallbacks {
  void onWrite(BLECharacteristic *c) override {

    String value = c->getValue();
    value.trim();
    if (value.length() == 0) return;

    Serial.print(F("CMD BLE: "));
    Serial.println(value);

    if (value.equalsIgnoreCase("start")) {
      startPendiente = true;   // ← CLAVE
      emergencia = false;
      Serial.println(F("START RECIBIDO (PENDIENTE)"));
    }
    else if (value.equalsIgnoreCase("stop")) {
      enviarDatos = false;
      startPendiente = false; 
      Serial.println(F("STOP"));
    }
    else if (value.equalsIgnoreCase("emergency")) {
      emergencia = true;
      enviarDatos = false;
      startPendiente = false; 
      emergencyChar->setValue("1");
      emergencyChar->notify();
      Serial.println(F("EMERGENCIA BLE"));
    }
  }
};

// -----------------------------------------------------------------------------
// ESPNOW
uint8_t peerAddress[] = {0x78, 0x1C, 0x3C, 0x2B, 0xC7, 0x74};

float angle2 = 0.0;

enum CmdType : uint8_t {
  CMD_NONE = 0,
  CMD_REQUEST_ANGLE,
  CMD_EMERGENCY
};

typedef struct __attribute__((packed)) {
  CmdType cmd;
  float angle;
} esp_message_t;

esp_message_t txMsg;
esp_message_t rxMsg;

void onReceive(const esp_now_recv_info *info, const uint8_t *data, int len) {
  if (len != sizeof(esp_message_t)) return;
  memcpy(&rxMsg, data, sizeof(rxMsg));
  angle2 = rxMsg.angle;
  //Serial.print(F("angle2: "));
  //Serial.println(angle2);
}

void sendCmd(CmdType cmd) {
  txMsg.cmd = cmd;
  txMsg.angle = 0.0;
  esp_now_send(peerAddress, (uint8_t *)&txMsg, sizeof(txMsg));
}
// -----------------------------------------------------------------------------
// checkAndInitIMUs

void checkAndInitIMUs() {
  // ---------------- IMU mano ----------------
  if (!dmpReadyHand) {
    if (mpuHand.dmpInitialize() == 0) {
      mpuHand.setDMPEnabled(true);
      mpuHand.resetFIFO();

      // limpiar FIFO residual mano
      while (mpuHand.getFIFOCount() > 0) {
        uint8_t dummy[64];
        mpuHand.getFIFOBytes(dummy, mpuHand.dmpGetFIFOPacketSize());
      }

      packetSizeHand = mpuHand.dmpGetFIFOPacketSize();
      dmpReadyHand = true;
      Serial.println(F("DMP Hand inicializada correctamente"));
    }
  }

  // ---------------- IMU dedo ----------------
  if (!dmpReadyFinger) {
    if (mpuFinger.dmpInitialize() == 0) {
      mpuFinger.setDMPEnabled(true);
      mpuFinger.resetFIFO();

      // limpiar FIFO residual dedo
      while (mpuFinger.getFIFOCount() > 0) {
        uint8_t dummy[64];
        mpuFinger.getFIFOBytes(dummy, mpuFinger.dmpGetFIFOPacketSize());
      }

      packetSizeFinger = mpuFinger.dmpGetFIFOPacketSize();
      dmpReadyFinger = true;
      Serial.println(F("DMP Finger inicializada correctamente"));
    }
  }
}


// -----------------------------------------------------------------------------
// SETUP
void setup() {
  Serial.begin(115200);
  pinMode(PIN_EMERGENCY, INPUT_PULLUP);

  Wire.begin();
  Wire.setClock(100000);

  // ---------------- BLE ----------------
  BLEDevice::init("ESP32_IMU_BLE");
  BLEServer *server = BLEDevice::createServer();
  BLEService *service = server->createService(SERVICE_UUID);

  dataChar = service->createCharacteristic(
    DATA_UUID,
    BLECharacteristic::PROPERTY_NOTIFY
  );
  dataChar->addDescriptor(new BLE2902());

  BLECharacteristic *controlChar = service->createCharacteristic(
    CONTROL_UUID,
    BLECharacteristic::PROPERTY_WRITE
  );
  controlChar->setCallbacks(new ControlCallback());

  emergencyChar = service->createCharacteristic(
    EMERGENCY_UUID,
    BLECharacteristic::PROPERTY_READ | BLECharacteristic::PROPERTY_NOTIFY
  );
  emergencyChar->addDescriptor(new BLE2902());
  emergencyChar->setValue("0");

  service->start();

  BLEAdvertising *adv = BLEDevice::getAdvertising();
  adv->addServiceUUID(SERVICE_UUID);
  adv->start();

  Serial.println(F("BLE listo"));

  // ---------------- IMUs ----------------
  mpuHand.initialize();
  if (mpuHand.dmpInitialize() == 0) {
    mpuHand.setDMPEnabled(true);
    mpuHand.resetFIFO();
    dmpReadyHand = true;
    packetSizeHand = mpuHand.dmpGetFIFOPacketSize();
  }

  mpuFinger.initialize();
  if (mpuFinger.dmpInitialize() == 0) {
    mpuFinger.setDMPEnabled(true);
    mpuFinger.resetFIFO();
    dmpReadyFinger = true;
    packetSizeFinger = mpuFinger.dmpGetFIFOPacketSize();
  }

  Serial.println(F("IMU + BLE OK"));

  // ---------------- ESP NOW ----------------
  WiFi.mode(WIFI_STA);
  WiFi.setSleep(true);

  if (esp_now_init() != ESP_OK) {
    Serial.println(F("ESP-NOW ERROR"));
    return;
  }

  esp_now_register_recv_cb(onReceive);

  esp_now_peer_info_t peer{};
  memcpy(peer.peer_addr, peerAddress, 6);
  peer.channel = 0;
  peer.encrypt = false;
  esp_now_add_peer(&peer);

  Serial.println(F("ESP-NOW listo"));
}

// -----------------------------------------------------------------------------
// LOOP
unsigned long lastBLENotify = 0;
unsigned long lastAngleReq = 0;

void loop() {
    // ------------------------- Emergencia -------------------------
    if (digitalRead(PIN_EMERGENCY) == LOW && !emergencia) {
        emergencia = true;
        enviarDatos = false;
        startPendiente = false;
        sendCmd(CMD_EMERGENCY);
        emergencyChar->setValue("1");
        emergencyChar->notify();
        Serial.println(F("EMERGENCIA"));
    }

    // ------------------ Pedir ángulo ESPNOW 10 Hz ------------------
    if (millis() - lastAngleReq > 100) {
        sendCmd(CMD_REQUEST_ANGLE);
        lastAngleReq = millis();
    }

    // ------ Ejecutar START pendiente si las IMUs están listas ------
    checkAndInitIMUs();
    if (startPendiente && dmpReadyHand && dmpReadyFinger && !emergencia) {
        enviarDatos = true;
        startPendiente = false;
        Serial.println(F("START EJECUTADO"));
    }

    // ----------------------------- FIFO -----------------------------
    uint16_t fifoCountHand   = mpuHand.getFIFOCount();
    uint16_t fifoCountFinger = mpuFinger.getFIFOCount();
    if (fifoCountHand >= 1024) {
        //Serial.println(F("FIFO overflow MANO"));
        mpuHand.resetFIFO();
    }
    if (fifoCountFinger >= 1024) {
        //Serial.println(F("FIFO overflow DEDO"));
        mpuFinger.resetFIFO();
    }

    // ---------------------- Procesado IMU y BLE ----------------------
    if (enviarDatos && dmpReadyHand && dmpReadyFinger) {
        if (mpuHand.dmpGetCurrentFIFOPacket(fifoBufferHand) && mpuFinger.dmpGetCurrentFIFOPacket(fifoBufferFinger)) {
            mpuHand.dmpGetQuaternion(&qHand, fifoBufferHand);
            mpuFinger.dmpGetQuaternion(&qFinger, fifoBufferFinger);
            mpuHand.dmpGetGravity(&gravityHand, &qHand);
            mpuFinger.dmpGetGravity(&gravityFinger, &qFinger);
            mpuHand.dmpGetYawPitchRoll(yprHand, &qHand, &gravityHand);
            mpuFinger.dmpGetYawPitchRoll(yprFinger, &qFinger, &gravityFinger);

            float pitchHand   = yprHand[1] * 180.0 / M_PI;
            float pitchFinger = yprFinger[1] * 180.0 / M_PI;
            
            int angle = constrain(abs(pitchFinger - pitchHand), 0, 180);
            
            // Envio BLE solo 50 Hz
            if (millis() - lastBLENotify > 20) {
                char json[256];
                snprintf(json, sizeof(json),
                    "{\"leftHand\":{\"active\":true,\"mcp_finger\":%.2f,\"mcp_thumb\":%.2f,\"effort\":0.8},"
                    "\"rightHand\":{\"active\":true,\"mcp_finger\":%d,\"mcp_thumb\":%d,\"effort\":0.6},"
                    "\"timestamp\":\"%lu\"}",
                    angle2, angle2, angle, angle, millis()
                );
                dataChar->setValue(json);
                dataChar->notify();
                lastBLENotify = millis();
                Serial.println(json);
            }
        }
    }
}
