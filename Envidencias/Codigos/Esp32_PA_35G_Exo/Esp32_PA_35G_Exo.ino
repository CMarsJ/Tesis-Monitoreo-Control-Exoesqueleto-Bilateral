/*
 * =============================================================================
 *  ESP32 - IMU DUAL + BLE + ESP-NOW  (VEXO — ajustado de 3 a 35 grados)
 *  Rehabilitación ACV — Flexión MCP con corrección automática de drift
 * =============================================================================
 */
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
#include "MPU6050.h"

// -----------------------------------------------------------------------------
// UUIDs BLE
#define SERVICE_UUID   "12345678-1234-1234-1234-123456789abc"
#define DATA_UUID      "12345678-1234-1234-1234-123456789ab1"
#define CONTROL_UUID   "12345678-1234-1234-1234-123456789ab2"
#define EMERGENCY_UUID "12345678-1234-1234-1234-123456789ab3"

// -----------------------------------------------------------------------------
// Ciclo
#define PERIOD_MS     21
#define OFFSET_IMU     0
#define OFFSET_ESPNOW  7
#define OFFSET_BLE    14

// -----------------------------------------------------------------------------
// Madgwick
// [C1] Beta bajado de 0.05 → 0.033: menos influencia del acelerómetro,
//      el filtro sigue más al giroscopio → mejor para movimientos lentos.
#define MW_BETA       0.033f
#define GYRO_SCALE    (1.0f / 131.0f * (float)M_PI / 180.0f)
#define MW_DT         (PERIOD_MS * 0.001f)
#define BIAS_SAMPLES  150

// =============================================================================
// Estructuras y variables globales
// =============================================================================
struct Quat { float w, x, y, z; };

struct MadgwickIMU {
  Quat  q    = {1.0f, 0.0f, 0.0f, 0.0f};
  float beta = MW_BETA;
  float biasGX=0, biasGY=0, biasGZ=0;
};

static MadgwickIMU mwHand;
static MadgwickIMU mwFinger;
static Quat  mw_q_ref      = {1.0f, 0.0f, 0.0f, 0.0f};
static bool  mw_calibrated = false;

// === RESET DEL CERO ===
static float MCP_angle_deg = 0.0f;
static float angleOffset   = 0.0f;
static float accFlexRef    = 0.0f;
static uint32_t tExtendido = 0;

static const uint32_t TIEMPO_CONFIRMACION_MS = 1800;   // ms en extensión antes de corregir
static const float    UMBRAL_EXTENDIDO_ACC   = 3.5f;   // °  — acelerómetro confirma extensión
static const float    UMBRAL_EXTENDIDO_INTEG = 5.0f;   // °  — ángulo integrado cerca de cero

// [C9] Ganancia de flexión. Mide rawAngle_max con flexGain=1.0 y luego:
//      flexGain = 35.0 / rawAngle_max
static float flexGain = 2.3f;

// [C3] Umbral velocidad angular relativa para distinguir reposo de movimiento.
//      Ruido natural MPU6050 (2 IMUs): ~0.06–0.12 rad/s
//      Movimiento intencional lento: > 0.20 rad/s
//      Valor elegido: 0.18 rad/s — por encima del ruido, por debajo del movimiento
static const float UMBRAL_GIRO_QUIETO = 0.18f;   // rad/s

// [C4] Filtro EMA para wRelMag — converge en ~10 ciclos (210 ms)
// [C5] Se resetea a 0 en calibrateZero()
static float wRelMagFiltered = 0.0f;
static const float EMA_W     = 0.30f;

// -----------------------------------------------------------------------------
// Cuaterniones
inline Quat quatConj(const Quat &q) {
  return {q.w, -q.x, -q.y, -q.z};
}

inline Quat quatMul(const Quat &p, const Quat &q) {
  return {
    p.w*q.w - p.x*q.x - p.y*q.y - p.z*q.z,
    p.w*q.x + p.x*q.w + p.y*q.z - p.z*q.y,
    p.w*q.y - p.x*q.z + p.y*q.w + p.z*q.x,
    p.w*q.z + p.x*q.y - p.y*q.x + p.z*q.w
  };
}

// -----------------------------------------------------------------------------
// BLE
BLECharacteristic *dataChar;
BLECharacteristic *emergencyChar;
bool bleConnected = false;

class ServerCallbacks : public BLEServerCallbacks {
  void onConnect(BLEServer *s) override {
    bleConnected = true;
    Serial.println(F("BLE cliente conectado"));
  }
  void onDisconnect(BLEServer *s) override {
    bleConnected = false;
    BLEDevice::getAdvertising()->start();
    Serial.println(F("BLE cliente desconectado"));
  }
};

// -----------------------------------------------------------------------------
portMUX_TYPE stateMux = portMUX_INITIALIZER_UNLOCKED;
volatile bool enviarDatos    = false;
volatile bool emergencia     = false;
volatile bool startPendiente = false;

#define STATE_WRITE_BEGIN  portENTER_CRITICAL(&stateMux)
#define STATE_WRITE_END    portEXIT_CRITICAL(&stateMux)

#define PIN_EMERGENCY 15

// -----------------------------------------------------------------------------
// IMUs
MPU6050 mpuHand(0x68);
MPU6050 mpuFinger(0x69);
bool imuHandOk   = false;
bool imuFingerOk = false;

// -----------------------------------------------------------------------------
// ESP-NOW
portMUX_TYPE angleMux = portMUX_INITIALIZER_UNLOCKED;
volatile float angle2 = 0.0f;
uint8_t peerAddress[] = {0xB0, 0xCB, 0xD8, 0x8A, 0xA5, 0x54};

enum CmdType : uint8_t { CMD_NONE=0, CMD_REQUEST_ANGLE, CMD_EMERGENCY };

typedef struct __attribute__((packed)) {
  CmdType  cmd;
  float    setpoint;
  float    angle_sensor;
  uint32_t timestamp;
} esp_message_t;

esp_message_t txMsg, rxMsg;
void sendCmd(CmdType cmd);

void onReceive(const esp_now_recv_info_t *info, const uint8_t *data, int len) {
  if (len != sizeof(esp_message_t)) return;
  memcpy(&rxMsg, data, sizeof(rxMsg));
  portENTER_CRITICAL(&angleMux);
  angle2 = rxMsg.angle_sensor;
  portEXIT_CRITICAL(&angleMux);
}

// -----------------------------------------------------------------------------
class ControlCallback : public BLECharacteristicCallbacks {
  void onWrite(BLECharacteristic *c) override {
    String value = c->getValue(); value.trim();
    if (value.length() == 0) return;
    Serial.print(F("CMD BLE: ")); Serial.println(value);

    if (value.equalsIgnoreCase("start")) {
      STATE_WRITE_BEGIN; startPendiente=true; emergencia=false; STATE_WRITE_END;
      Serial.println(F("START RECIBIDO"));
    }
    else if (value.equalsIgnoreCase("stop")) {
      STATE_WRITE_BEGIN; enviarDatos=false; startPendiente=false; STATE_WRITE_END;
      Serial.println(F("STOP"));
    }
    else if (value.equalsIgnoreCase("emergency")) {
      STATE_WRITE_BEGIN; emergencia=true; enviarDatos=false; startPendiente=false; STATE_WRITE_END;
      sendCmd(CMD_EMERGENCY);
      if (bleConnected) { emergencyChar->setValue("1"); emergencyChar->notify(); }
      Serial.println(F("EMERGENCIA BLE"));
    }
  }
};

void sendCmd(CmdType cmd) {
  txMsg.cmd=cmd; txMsg.timestamp=micros();
  esp_now_send(peerAddress,(uint8_t*)&txMsg,sizeof(txMsg));
}

// -----------------------------------------------------------------------------
bool initIMU(MPU6050 &mpu, const char *name) {
  mpu.initialize();
  if (!mpu.testConnection()) {
    Serial.print(F("Sin conexión I2C: ")); Serial.println(name); return false;
  }
  mpu.setFullScaleAccelRange(MPU6050_ACCEL_FS_2);
  mpu.setDLPFMode(MPU6050_DLPF_BW_10);
  mpu.setFullScaleGyroRange(MPU6050_GYRO_FS_250);
  Serial.print(F("IMU OK: ")); Serial.println(name);
  return true;
}

void checkAndInitIMUs() {
  if (!imuHandOk)   imuHandOk   = initIMU(mpuHand,   "Hand");
  if (!imuFingerOk) imuFingerOk = initIMU(mpuFinger, "Finger");
}

// -----------------------------------------------------------------------------
static void madgwickUpdate(MadgwickIMU &imu,
                            float gx, float gy, float gz,
                            float ax, float ay, float az) {
  float q0=imu.q.w, q1=imu.q.x, q2=imu.q.y, q3=imu.q.z;
  float s0=0, s1=0, s2=0, s3=0;

  float norm = sqrtf(ax*ax + ay*ay + az*az);
  if (norm > 1e-6f) {
    ax/=norm; ay/=norm; az/=norm;
    float fg0 = 2*(q1*q3 - q0*q2) - ax;
    float fg1 = 2*(q0*q1 + q2*q3) - ay;
    float fg2 = 2*(0.5f - q1*q1 - q2*q2) - az;
    s0 = -2*q2*fg0 + 2*q1*fg1;
    s1 =  2*q3*fg0 + 2*q0*fg1 - 4*q1*fg2;
    s2 = -2*q0*fg0 + 2*q3*fg1 - 4*q2*fg2;
    s3 =  2*q1*fg0 + 2*q2*fg1;
    norm = sqrtf(s0*s0 + s1*s1 + s2*s2 + s3*s3);
    if (norm > 1e-10f) { s0/=norm; s1/=norm; s2/=norm; s3/=norm; }
  }

  float qd0 = 0.5f*(-q1*gx - q2*gy - q3*gz) - imu.beta*s0;
  float qd1 = 0.5f*( q0*gx + q2*gz - q3*gy) - imu.beta*s1;
  float qd2 = 0.5f*( q0*gy - q1*gz + q3*gx) - imu.beta*s2;
  float qd3 = 0.5f*( q0*gz + q1*gy - q2*gx) - imu.beta*s3;

  q0 += qd0*MW_DT; q1 += qd1*MW_DT; q2 += qd2*MW_DT; q3 += qd3*MW_DT;
  norm = sqrtf(q0*q0 + q1*q1 + q2*q2 + q3*q3);
  if (norm < 1e-10f) return;
  imu.q = {q0/norm, q1/norm, q2/norm, q3/norm};
}

// -----------------------------------------------------------------------------
static void calibrateGyroBias() {
  Serial.println(F("[BIAS] Mano QUIETA y dedo EXTENDIDO — midiendo bias..."));

  mwHand.q   = {1.0f, 0.0f, 0.0f, 0.0f};
  mwFinger.q = {1.0f, 0.0f, 0.0f, 0.0f};

  double sGxH=0, sGyH=0, sGzH=0;
  double sGxF=0, sGyF=0, sGzF=0;

  for (int i = 0; i < BIAS_SAMPLES; i++) {
    int16_t axH,ayH,azH,gxH,gyH,gzH;
    int16_t axF,ayF,azF,gxF,gyF,gzF;
    mpuHand.getMotion6(&axH,&ayH,&azH,&gxH,&gyH,&gzH);
    mpuFinger.getMotion6(&axF,&ayF,&azF,&gxF,&gyF,&gzF);

    sGxH+=gxH; sGyH+=gyH; sGzH+=gzH;
    sGxF+=gxF; sGyF+=gyF; sGzF+=gzF;

    madgwickUpdate(mwHand,
      (float)gxH*GYRO_SCALE, (float)gyH*GYRO_SCALE, (float)gzH*GYRO_SCALE,
      (float)axH, (float)ayH, (float)azH);
    madgwickUpdate(mwFinger,
      (float)gxF*GYRO_SCALE, (float)gyF*GYRO_SCALE, (float)gzF*GYRO_SCALE,
      (float)axF, (float)ayF, (float)azF);

    delay(PERIOD_MS);
  }

  mwHand.biasGX   = (float)(sGxH/BIAS_SAMPLES) * GYRO_SCALE;
  mwHand.biasGY   = (float)(sGyH/BIAS_SAMPLES) * GYRO_SCALE;
  mwHand.biasGZ   = (float)(sGzH/BIAS_SAMPLES) * GYRO_SCALE;
  mwFinger.biasGX = (float)(sGxF/BIAS_SAMPLES) * GYRO_SCALE;
  mwFinger.biasGY = (float)(sGyF/BIAS_SAMPLES) * GYRO_SCALE;
  mwFinger.biasGZ = (float)(sGzF/BIAS_SAMPLES) * GYRO_SCALE;

  Serial.println(F("[BIAS] OK"));
}

// -----------------------------------------------------------------------------
static void calibrateZero() {
  mw_q_ref = quatMul(quatConj(mwHand.q), mwFinger.q);

  int16_t axH,ayH,azH,gxH,gyH,gzH;
  int16_t axF,ayF,azF,gxF,gyF,gzF;

  mpuHand.getMotion6(&axH,&ayH,&azH,&gxH,&gyH,&gzH);
  mpuFinger.getMotion6(&axF,&ayF,&azF,&gxF,&gyF,&gzF);

  float aMagH = sqrtf((float)(axH*axH + ayH*ayH + azH*azH)) / 16384.0f;
  float aMagF = sqrtf((float)(axF*axF + ayF*ayF + azF*azF)) / 16384.0f;

  if (aMagH > 0.85f && aMagH < 1.15f && aMagF > 0.85f && aMagF < 1.15f) {
    float tiltH = atan2f(axH/16384.0f, azH/16384.0f);
    float tiltF = atan2f(axF/16384.0f, azF/16384.0f);
    accFlexRef = tiltF - tiltH;
  } else {
    accFlexRef = 0.0f;
  }

  mw_calibrated = true;
  tExtendido    = 0;

  // [C2] Ciclos de calentamiento de Madgwick: captura el residual inicial
  // y lo usa como offset para que el ángulo arranque en 0° real.
  Serial.println(F("[ZERO] Capturando offset inicial (10 ciclos)..."));
  float sumRaw = 0.0f;
  for (int i = 0; i < 10; i++) {
    int16_t ax,ay,az,gx,gy,gz;

    mpuHand.getMotion6(&ax,&ay,&az,&gx,&gy,&gz);
    madgwickUpdate(mwHand,
      (float)gx*GYRO_SCALE - mwHand.biasGX,
      (float)gy*GYRO_SCALE - mwHand.biasGY,
      (float)gz*GYRO_SCALE - mwHand.biasGZ,
      (float)ax, (float)ay, (float)az);

    mpuFinger.getMotion6(&ax,&ay,&az,&gx,&gy,&gz);
    madgwickUpdate(mwFinger,
      (float)gx*GYRO_SCALE - mwFinger.biasGX,
      (float)gy*GYRO_SCALE - mwFinger.biasGY,
      (float)gz*GYRO_SCALE - mwFinger.biasGZ,
      (float)ax, (float)ay, (float)az);

    Quat qRel   = quatMul(quatConj(mwHand.q), mwFinger.q);
    Quat qCalib = quatMul(quatConj(mw_q_ref), qRel);
    float n = sqrtf(qCalib.w*qCalib.w + qCalib.x*qCalib.x +
                    qCalib.y*qCalib.y + qCalib.z*qCalib.z);
    if (n > 1e-6f) {
      float cosHalf = constrain(fabsf(qCalib.w / n), 0.0f, 1.0f);
      sumRaw += 2.0f * acosf(cosHalf) * RAD_TO_DEG;
    }
    delay(PERIOD_MS);
  }

  // Offset inicial cancela el residual de Madgwick post-calibración
  angleOffset = -(sumRaw / 10.0f);
  MCP_angle_deg = 0.0f;

  // [C5] Reset del filtro de velocidad angular para evitar bloqueo del cero
  wRelMagFiltered = 0.0f;

  Serial.printf("[ZERO] accFlexRef=%.2f°  offsetInicial=%.2f°\n",
                accFlexRef * RAD_TO_DEG, angleOffset);
}

// -----------------------------------------------------------------------------
static void updateIMUs() {
  if (!imuHandOk || !imuFingerOk) return;
  int16_t ax,ay,az,gx,gy,gz;

  mpuHand.getMotion6(&ax,&ay,&az,&gx,&gy,&gz);
  madgwickUpdate(mwHand,
    (float)gx*GYRO_SCALE - mwHand.biasGX,
    (float)gy*GYRO_SCALE - mwHand.biasGY,
    (float)gz*GYRO_SCALE - mwHand.biasGZ,
    (float)ax, (float)ay, (float)az);

  mpuFinger.getMotion6(&ax,&ay,&az,&gx,&gy,&gz);
  madgwickUpdate(mwFinger,
    (float)gx*GYRO_SCALE - mwFinger.biasGX,
    (float)gy*GYRO_SCALE - mwFinger.biasGY,
    (float)gz*GYRO_SCALE - mwFinger.biasGZ,
    (float)ax, (float)ay, (float)az);
}

// -----------------------------------------------------------------------------
static float computeRelativeAngle() {
  if (!mw_calibrated) return 0.0f;

  Quat qRel   = quatMul(quatConj(mwHand.q), mwFinger.q);
  Quat qCalib = quatMul(quatConj(mw_q_ref), qRel);

  float n = sqrtf(qCalib.w*qCalib.w + qCalib.x*qCalib.x +
                  qCalib.y*qCalib.y + qCalib.z*qCalib.z);
  if (n < 1e-6f) return 0.0f;

  float cosHalf = constrain(fabsf(qCalib.w / n), 0.0f, 1.0f);
  float rawAngle = 2.0f * acosf(cosHalf) * RAD_TO_DEG;

  if (mw_calibrated && rawAngle > 10.0f) {
    tExtendido = 0;

    float finalAngle = (rawAngle + angleOffset) * flexGain;

    return constrain(finalAngle, 3.0f, 36.0f);
  }

  // Lectura del acelerómetro para detectar extensión física
  int16_t axH,ayH,azH,gxH,gyH,gzH;
  int16_t axF,ayF,azF,gxF,gyF,gzF;
  mpuHand.getMotion6(&axH,&ayH,&azH,&gxH,&gyH,&gzH);
  mpuFinger.getMotion6(&axF,&ayF,&azF,&gxF,&gyF,&gzF);

  float aMagH = sqrtf((float)(axH*axH + ayH*ayH + azH*azH)) / 16384.0f;
  float aMagF = sqrtf((float)(axF*axF + ayF*ayF + azF*azF)) / 16384.0f;

  // flexAcc = 999 si el acelerómetro está bajo aceleración dinámica (no válido)
  float flexAcc = 999.0f;
  if (aMagH > 0.85f && aMagH < 1.15f && aMagF > 0.85f && aMagF < 1.15f) {
    float tiltH = atan2f(axH/16384.0f, azH/16384.0f);
    float tiltF = atan2f(axF/16384.0f, azF/16384.0f);
    flexAcc = (tiltF - tiltH - accFlexRef) * RAD_TO_DEG;
  }

  // [C3][C4] Velocidad angular relativa filtrada — detecta movimiento intencional
  // sin confundirlo con el ruido natural del sensor (~0.06–0.12 rad/s en reposo)
  float wRx = (float)(gxF - gxH) * GYRO_SCALE;
  float wRy = (float)(gyF - gyH) * GYRO_SCALE;
  float wRz = (float)(gzF - gzH) * GYRO_SCALE;
  float wRelMag = sqrtf(wRx*wRx + wRy*wRy + wRz*wRz);

  // EMA_W=0.30 → converge en ~10 ciclos (210 ms); filtra spikes de ruido
  wRelMagFiltered += EMA_W * (wRelMag - wRelMagFiltered);
  bool giroQuieto = wRelMagFiltered < UMBRAL_GIRO_QUIETO;

  // [C7] Condición de reset de cero (sin redundancia):
  //   1. acelerómetro confirma extensión física (< 4.5°)
  //   2. ángulo integrado cerca de cero (< 4.0°)
  //   3. sin movimiento intencional en curso
  bool condicionExtendido = (fabsf(flexAcc) < UMBRAL_EXTENDIDO_ACC) &&
                            (fabsf(rawAngle + angleOffset) < UMBRAL_EXTENDIDO_INTEG) &&
                            giroQuieto;

  if (condicionExtendido) {
    if (tExtendido == 0) tExtendido = millis();
    if (millis() - tExtendido >= TIEMPO_CONFIRMACION_MS) {
      // [C10] Ratio 0.85/0.15 (antes 0.90/0.10) → corrección más rápida
      angleOffset = angleOffset * 0.85f + (-rawAngle) * 0.15f;
    }
  } else {
    tExtendido = 0;
  }

  // [C9] Aplicar ganancia de flexión
  float finalAngle = (rawAngle + angleOffset) * flexGain;

  // [C6] Debug con wRelMagFiltered (valor real usado en la condición)
  static uint32_t lastDbg = 0;
  if (millis() - lastDbg > 300) {
    lastDbg = millis();
    Serial.printf("[ANGLE] raw=%.1f  off=%.2f  final=%.1f  acc=%.1f  wFilt=%.3f  ext=%d\n",
                  rawAngle, angleOffset, finalAngle, flexAcc,
                  wRelMagFiltered, (int)condicionExtendido);
  }

  return constrain(finalAngle, 3.0f, 346.0f);
}

// =============================================================================
// SETUP
// =============================================================================
void setup() {
  Serial.begin(115200);
  pinMode(PIN_EMERGENCY, INPUT_PULLDOWN);
  Wire.begin();
  Wire.setClock(400000);

  imuHandOk   = initIMU(mpuHand,   "Hand");
  imuFingerOk = initIMU(mpuFinger, "Finger");

  BLEDevice::init("ESP32_IMU_BLE");
  BLEDevice::setMTU(512);
  BLEServer  *server  = BLEDevice::createServer();
  server->setCallbacks(new ServerCallbacks());
  BLEService *service = server->createService(SERVICE_UUID);

  dataChar = service->createCharacteristic(DATA_UUID, BLECharacteristic::PROPERTY_NOTIFY);
  dataChar->addDescriptor(new BLE2902());

  BLECharacteristic *controlChar = service->createCharacteristic(
      CONTROL_UUID, BLECharacteristic::PROPERTY_WRITE);
  controlChar->setCallbacks(new ControlCallback());

  emergencyChar = service->createCharacteristic(
      EMERGENCY_UUID,
      BLECharacteristic::PROPERTY_READ | BLECharacteristic::PROPERTY_NOTIFY);
  emergencyChar->addDescriptor(new BLE2902());
  emergencyChar->setValue("0");

  service->start();
  BLEDevice::getAdvertising()->addServiceUUID(SERVICE_UUID);
  BLEDevice::getAdvertising()->start();
  Serial.println(F("BLE listo"));

  WiFi.mode(WIFI_STA);
  WiFi.setSleep(false);
  if (esp_now_init() != ESP_OK) { Serial.println(F("ESP-NOW ERROR")); return; }
  esp_now_register_recv_cb(onReceive);
  esp_now_peer_info_t peer{};
  memcpy(peer.peer_addr, peerAddress, 6);
  peer.channel=0; peer.encrypt=false;
  esp_now_add_peer(&peer);

  Serial.println(F("Setup completo — envía 'start' por BLE"));
}

// =============================================================================
// LOOP
// =============================================================================
unsigned long cycleStart = 0;
bool didIMU=false, didESPNOW=false, didBLE=false;
int  cachedAngle  = 0;
bool imuDataValid = false;

// [C8] EMA_ALPHA bajado de 0.25 a 0.15: menos lag sin sacrificar suavidad
static float angleFiltered   = 0.0f;
static const float EMA_ALPHA = 0.15f;

void loop() {
  unsigned long now = millis();

  // --- Emergencia física (botón) ---
  {
    static unsigned long lastDebounce = 0;
    static bool lastBtnState = LOW;
    bool cur = digitalRead(PIN_EMERGENCY);
    if (cur==HIGH && lastBtnState==LOW && (millis()-lastDebounce) > 50) {
      lastDebounce = millis();
      bool ya;
      portENTER_CRITICAL(&stateMux); ya=emergencia; portEXIT_CRITICAL(&stateMux);
      if (!ya) {
        STATE_WRITE_BEGIN;
        emergencia=true; enviarDatos=false; startPendiente=false;
        STATE_WRITE_END;
        sendCmd(CMD_EMERGENCY);
        if (bleConnected) { emergencyChar->setValue("1"); emergencyChar->notify(); }
        Serial.println(F("EMERGENCIA FÍSICA"));
      }
    }
    lastBtnState = cur;
  }

  if (!imuHandOk || !imuFingerOk) checkAndInitIMUs();

  // --- START pendiente ---
  {
    bool sp, em;
    portENTER_CRITICAL(&stateMux); sp=startPendiente; em=emergencia; portEXIT_CRITICAL(&stateMux);

    if (sp && imuHandOk && imuFingerOk && !em) {
      calibrateGyroBias();
      calibrateZero();
      STATE_WRITE_BEGIN; enviarDatos=true; startPendiente=false; STATE_WRITE_END;
      angleFiltered = 0.0f;
      Serial.println(F("Sistema iniciado — prueba flexión y extensión"));
    }
  }

  // --- Ciclo escalonado ---
  if (now - cycleStart >= PERIOD_MS) {
    cycleStart += PERIOD_MS;
    if (now - cycleStart >= PERIOD_MS) cycleStart = now;
    didIMU=didESPNOW=didBLE=false;
    imuDataValid=false;
  }
  unsigned long elapsed = now - cycleStart;

  // ETAPA 1 — IMU + Madgwick + cálculo de ángulo
  if (!didIMU && elapsed >= OFFSET_IMU) {
    didIMU = true;
    bool enviando;
    portENTER_CRITICAL(&stateMux); enviando=enviarDatos; portEXIT_CRITICAL(&stateMux);

    if (enviando && imuHandOk && imuFingerOk) {
      updateIMUs();
      float rawMCP   = computeRelativeAngle();
      MCP_angle_deg  = rawMCP;
      angleFiltered += EMA_ALPHA * (rawMCP - angleFiltered);
      cachedAngle    = (int)angleFiltered;
      imuDataValid   = true;
    }
  }

  // ETAPA 2 — ESP-NOW
  if (!didESPNOW && elapsed >= OFFSET_ESPNOW) {
    didESPNOW = true;
    bool em, enviando;
    portENTER_CRITICAL(&stateMux); em=emergencia; enviando=enviarDatos; portEXIT_CRITICAL(&stateMux);
    if (!em && enviando) {
      txMsg.setpoint = (float)cachedAngle;
      sendCmd(CMD_REQUEST_ANGLE);
    }
  }

  // ETAPA 3 — BLE
  if (!didBLE && elapsed >= OFFSET_BLE) {
    didBLE = true;
    bool enviando;
    portENTER_CRITICAL(&stateMux); enviando=enviarDatos; portEXIT_CRITICAL(&stateMux);

    if (enviando && imuDataValid) {
      float a2;
      portENTER_CRITICAL(&angleMux); a2=angle2; portEXIT_CRITICAL(&angleMux);

      char json[256];
      snprintf(json, sizeof(json),
        "{\"leftHand\":{\"active\":true,\"mcp_finger\":%.2f,\"mcp_thumb\":%.2f,\"effort\":0.8},"
        "\"rightHand\":{\"active\":true,\"mcp_finger\":%d,\"mcp_thumb\":%d,\"effort\":0.6},"
        "\"timestamp\":\"%lu\"}",
        a2, a2, cachedAngle, cachedAngle, millis());
      dataChar->setValue(json);
      dataChar->notify();
    }
  }
}
