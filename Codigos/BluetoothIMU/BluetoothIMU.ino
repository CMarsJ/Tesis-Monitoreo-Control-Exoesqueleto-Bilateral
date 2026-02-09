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
bool enviarDatos = false;
bool emergencia = false;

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

    String value = c->getValue();  // ✅ en ESP32 3.3.4
    value.trim();                 // elimina \n \r espacios

    Serial.print("📩 Comando BLE recibido: [");
    Serial.print(value);
    Serial.println("]");

    if (value.equalsIgnoreCase("start")) {
      enviarDatos = true;
      emergencia = false;
      Serial.println("▶ START recibido");
    }
    else if (value.equalsIgnoreCase("stop")) {
      enviarDatos = false;
      Serial.println("⏹ STOP recibido");
    }
    else if (value.equalsIgnoreCase("emergency")) {
      emergencia = true;
      enviarDatos = false;
      emergencyChar->setValue("1");
      emergencyChar->notify();
      Serial.println("🚨 EMERGENCIA BLE");
    }
  }
};


// -----------------------------------------------------------------------------
// SETUP
void setup() {
  Serial.begin(115200);
  pinMode(PIN_EMERGENCY, INPUT_PULLUP);

  Wire.begin();
  Wire.setClock(200000);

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

  BLEAdvertising *advertising = BLEDevice::getAdvertising();
  advertising->addServiceUUID(SERVICE_UUID);
  advertising->start();

  Serial.println("✅ BLE listo");

  // ---------------- IMU MANO ----------------
  mpuHand.initialize();
  if (mpuHand.dmpInitialize() == 0) {
    mpuHand.setDMPEnabled(true);
    dmpReadyHand = true;
    packetSizeHand = mpuHand.dmpGetFIFOPacketSize();
  }

  // ---------------- IMU DEDO ----------------
  mpuFinger.initialize();
  if (mpuFinger.dmpInitialize() == 0) {
    mpuFinger.setDMPEnabled(true);
    dmpReadyFinger = true;
    packetSizeFinger = mpuFinger.dmpGetFIFOPacketSize();
  }

  Serial.println("🎯 Sistema IMU + BLE operativo");
}

// -----------------------------------------------------------------------------
// LOOP
void loop() {

  // Emergencia física
  if (digitalRead(PIN_EMERGENCY) == LOW && !emergencia) {
    emergencia = true;
    enviarDatos = false;
    emergencyChar->setValue("1");
    emergencyChar->notify();
    Serial.println("🚨 EMERGENCIA FÍSICA");
    delay(500);
  }

  if (!enviarDatos || emergencia) return;
  if (!dmpReadyHand || !dmpReadyFinger) return;

  if (mpuHand.dmpGetCurrentFIFOPacket(fifoBufferHand) &&
      mpuFinger.dmpGetCurrentFIFOPacket(fifoBufferFinger)) {

    mpuHand.dmpGetQuaternion(&qHand, fifoBufferHand);
    mpuFinger.dmpGetQuaternion(&qFinger, fifoBufferFinger);
    mpuHand.dmpGetGravity(&gravityHand, &qHand);
    mpuFinger.dmpGetGravity(&gravityFinger, &qFinger);
    mpuHand.dmpGetYawPitchRoll(yprHand, &qHand, &gravityHand);
    mpuFinger.dmpGetYawPitchRoll(yprFinger, &qFinger, &gravityFinger);

    float pitchHand = yprHand[1] * 180 / M_PI;
    float pitchFinger = yprFinger[1] * 180 / M_PI;
    int angle = constrain(abs(pitchFinger - pitchHand), 0, 90);

    char json[128];
    snprintf(json, sizeof(json),
      "{\"angle\":%d,\"time\":%lu}",
      angle, millis()
    );

    dataChar->setValue(json);
    dataChar->notify();
    Serial.println(json);

    delay(200);
  }
}
