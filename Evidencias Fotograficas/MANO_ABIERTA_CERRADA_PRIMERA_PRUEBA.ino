#include "Wire.h"
#include "I2Cdev.h"
#include "MPU6050_6Axis_MotionApps20.h"

// Dos IMU: mano (AD0 = GND -> 0x68) y dedo (AD0 = 3.3V -> 0x69)
MPU6050 mpuHand(0x68);
MPU6050 mpuFinger(0x69);

// Control DMP
bool dmpReadyHand = false, dmpReadyFinger = false;
uint8_t devStatusHand, devStatusFinger;
uint16_t packetSizeHand, packetSizeFinger;
uint8_t fifoBufferHand[64], fifoBufferFinger[64];

// Variables de orientación
Quaternion qHand, qFinger;
VectorFloat gravityHand, gravityFinger;
float yprHand[3], yprFinger[3];

void setup() {
  Serial.begin(115200);
  delay(1000);
  Serial.println("Iniciando IMUs...");
  Wire.begin();
  Wire.setClock(200000);

  // IMU de la mano
  mpuHand.initialize();
  delay(100);
  if (mpuHand.testConnection()) Serial.println("MPU6050 (mano) conectado.");
  else { Serial.println("Error IMU mano"); while (1); }

  delay(500);
  // IMU del dedo
  mpuFinger.initialize();
  delay(100);
  if (mpuFinger.testConnection()) Serial.println("MPU6050 (dedo) conectado.");
  else { Serial.println("Error IMU dedo"); while (1); }

  // Inicializa DMP mano
  devStatusHand = mpuHand.dmpInitialize();
  if (devStatusHand != 0) { delay(1000); devStatusHand = mpuHand.dmpInitialize(); }
  if (devStatusHand == 0) {
    mpuHand.setDMPEnabled(true);
    dmpReadyHand = true;
    packetSizeHand = mpuHand.dmpGetFIFOPacketSize();
    Serial.println("> DMP (mano) listo.");
  } else Serial.println("Error al iniciar DMP (mano).");

  // Inicializa DMP dedo
  devStatusFinger = mpuFinger.dmpInitialize();
  if (devStatusFinger != 0) { delay(1000); devStatusFinger = mpuFinger.dmpInitialize(); }
  if (devStatusFinger == 0) {
    mpuFinger.setDMPEnabled(true);
    dmpReadyFinger = true;
    packetSizeFinger = mpuFinger.dmpGetFIFOPacketSize();
    Serial.println("> DMP (dedo) listo.");
  } else Serial.println("Error al iniciar DMP (dedo).");

  Serial.println("\nSistema listo: mostrando ángulos y diferencias relativas...");
}

void loop() {
  if (!dmpReadyHand || !dmpReadyFinger) return;

  if (mpuHand.dmpGetCurrentFIFOPacket(fifoBufferHand) &&
      mpuFinger.dmpGetCurrentFIFOPacket(fifoBufferFinger)) {

    // Cuaterniones y gravedad
    mpuHand.dmpGetQuaternion(&qHand, fifoBufferHand);
    mpuFinger.dmpGetQuaternion(&qFinger, fifoBufferFinger);
    mpuHand.dmpGetGravity(&gravityHand, &qHand);
    mpuFinger.dmpGetGravity(&gravityFinger, &qFinger);
    mpuHand.dmpGetYawPitchRoll(yprHand, &qHand, &gravityHand);
    mpuFinger.dmpGetYawPitchRoll(yprFinger, &qFinger, &gravityFinger);

    // Convierte a grados
    float yawHand = yprHand[0] * 180 / M_PI;
    float pitchHand = yprHand[1] * 180 / M_PI;
    float rollHand = yprHand[2] * 180 / M_PI;
    float yawFinger = yprFinger[0] * 180 / M_PI;
    float pitchFinger = yprFinger[1] * 180 / M_PI;
    float rollFinger = yprFinger[2] * 180 / M_PI;

    // Diferencias relativas
    float relYaw = yawFinger - yawHand;
    float relPitch = pitchFinger - pitchHand;
    float relRoll = rollFinger - rollHand;

    // ---- Clasificación de apertura/cierre ----
    String estado;
    if (abs(relPitch) < 10) estado = "MANO ABIERTA";
    else if (abs(relPitch) < 60) estado = "MANO SEMI-CERRADA";
    else estado = "MANO CERRADA";

    // ---- Impresión ----
    Serial.println("=== DATOS ===");
    Serial.print("Pitch Mano: "); Serial.print(pitchHand);
    Serial.print("  Pitch Dedo: "); Serial.print(pitchFinger);
    Serial.print("  ΔPitch: "); Serial.print(relPitch);
    Serial.print("  -> "); Serial.println(estado);
    Serial.println("=============================\n");

    delay(150);
  }
}
