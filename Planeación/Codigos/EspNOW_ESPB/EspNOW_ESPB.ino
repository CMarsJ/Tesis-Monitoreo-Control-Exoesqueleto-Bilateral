// =============================================================================
// ESP32 - CONTROLADOR PD + COMPENSACIÓN DE DEADZONE + VL6180X + ESP-NOW
// =============================================================================

#include <Wire.h>
#include <WiFi.h>
#include <esp_now.h>
#include <math.h>
#include "Adafruit_VL6180X.h"

Adafruit_VL6180X vl;

// ─────────────────────────────────────────────────────────────────────────────
// [ESP-NOW] ESTRUCTURAS
// ─────────────────────────────────────────────────────────────────────────────
enum CmdType : uint8_t { CMD_NONE = 0, CMD_REQUEST_ANGLE, CMD_EMERGENCY };
typedef struct __attribute__((packed)) {
  CmdType  cmd;
  float    setpoint;
  float    angle_sensor;
  uint32_t timestamp;
} esp_message_t;

esp_message_t rxMsg, txMsg;
uint8_t peerAddress[] = {0xF4, 0x2D, 0xC9, 0x65, 0x0C, 0xDC};

// ─────────────────────────────────────────────────────────────────────────────
// PINES
// ─────────────────────────────────────────────────────────────────────────────
const int AIN1 = 26, AIN2 = 27, PWMA = 25, STBY = 32;
const int pwmFreq = 6000, pwmResolution = 8, pwmChannel = 0;

// ─────────────────────────────────────────────────────────────────────────────
// TIEMPO
// ─────────────────────────────────────────────────────────────────────────────
const uint32_t T_MS = 100;
uint32_t ultimoTiempo = 0;

// ─────────────────────────────────────────────────────────────────────────────
// SISTEMA
// ─────────────────────────────────────────────────────────────────────────────
const float V_ALIM           = 12.0;
const float R_BRAZO          = 43.0;
const float theta_offset     = 0.0;
const float ajuste_distancia = 14;

// ─────────────────────────────────────────────────────────────────────────────
// CONTROLADOR PD
// ─────────────────────────────────────────────────────────────────────────────
float Kp = 26.6186;
float Kd = 1.4604;
float N  = 3;

const float DEADZONE = 2.0;

float errorAnterior      = 0;
float derivativaFiltrada = 0;
float referencia         = 0.0f;
float theta_actual       = 0.0f;

// ─────────────────────────────────────────────────────────────────────────────
// FILTRO SENSOR
// ─────────────────────────────────────────────────────────────────────────────
const int   SENSOR_SAMPLES    = 4;
const float ALPHA_SENSOR      = 0.05f;
const int   SENSOR_TIMEOUT_MS = 1;
const float MAX_DELTA_SAMPLE  = 0.5f;

float filtered = -1;

// ─────────────────────────────────────────────────────────────────────────────
// FLAGS
// ─────────────────────────────────────────────────────────────────────────────
volatile bool emergencyStop   = false;
volatile bool newAnglePending = false;

// ─────────────────────────────────────────────────────────────────────────────
// SENSOR
// ─────────────────────────────────────────────────────────────────────────────
void leerSensor() {
  uint8_t muestras[SENSOR_SAMPLES];
  int count = 0;
  static float muestra_anterior = -1;

  for (int i = 0; i < SENSOR_SAMPLES; i++) {
    uint32_t t0 = millis();
    while (!vl.isRangeComplete()) {
      if (millis() - t0 > SENSOR_TIMEOUT_MS) break;
    }
    uint8_t r  = vl.readRangeResult();
    uint8_t st = vl.readRangeStatus();

    if (st == VL6180X_ERROR_NONE) {
      float val = (float)r;

      // ── Limitador de delta entre muestras ──
      if (muestra_anterior > 0) {
        float delta = val - muestra_anterior;
        delta = constrain(delta, -MAX_DELTA_SAMPLE, MAX_DELTA_SAMPLE);
        val = muestra_anterior + delta;
      }
      muestra_anterior  = val;
      muestras[count++] = (uint8_t)val;
    }
    vl.startRange();
  }

  if (count < 3) return;

  // ── Ordenar ──
  for (int i = 0; i < count - 1; i++)
    for (int j = i + 1; j < count; j++)
      if (muestras[j] < muestras[i]) {
        uint8_t t = muestras[i]; muestras[i] = muestras[j]; muestras[j] = t;
      }

  // ── Mediana + Media de valores centrales ──
  float med  = muestras[count / 2];
  float suma = 0; int usados = 0;
  for (int i = 1; i < count - 1; i++) { suma += muestras[i]; usados++; }
  float medida = 0.5f * med + 0.5f * (suma / usados);

  // ── Filtro EMA ──
  if (filtered < 0) filtered = medida;
  filtered = filtered + ALPHA_SENSOR * (medida - filtered);

  // ── Cuantización a 0.1 ──
  static float last_val = -999;
  float current = round(filtered * 10.0f) / 10.0f;
  if (fabs(current - last_val) >= 0.1f) last_val = current;
  filtered = last_val;
}

// ─────────────────────────────────────────────────────────────────────────────
// DEADZONE
// ─────────────────────────────────────────────────────────────────────────────
float compensarDeadZone(float u) {
  if (abs(u) < 0.2) return 0;
  if (u > 0) return u + DEADZONE;
  else       return u - DEADZONE;
}

// ─────────────────────────────────────────────────────────────────────────────
// MOTOR
// ─────────────────────────────────────────────────────────────────────────────
void setupMotor() {
  pinMode(AIN1, OUTPUT); pinMode(AIN2, OUTPUT); pinMode(STBY, OUTPUT);
  ledcAttachChannel(PWMA, pwmFreq, pwmResolution, pwmChannel);
  ledcWrite(PWMA, 0); digitalWrite(STBY, HIGH);
}

int setMotor(float u) {
  int pwm = (int)(abs(u) / V_ALIM * 255.0);
  pwm = constrain(pwm, 0, 255);
  if (u > 0)      { digitalWrite(AIN1, LOW);  digitalWrite(AIN2, HIGH); }
  else if (u < 0) { digitalWrite(AIN1, HIGH); digitalWrite(AIN2, LOW);  }
  else            { digitalWrite(AIN1, LOW);  digitalWrite(AIN2, LOW);  }
  ledcWrite(PWMA, pwm);
  return pwm;
}

// ─────────────────────────────────────────────────────────────────────────────
// ESP-NOW
// ─────────────────────────────────────────────────────────────────────────────
void OnDataSent(const wifi_tx_info_t *info, esp_now_send_status_t status) {}

void OnDataRecv(const esp_now_recv_info_t *info, const uint8_t *incomingData, int len) {
  if (len != sizeof(esp_message_t)) return;
  memcpy(&rxMsg, incomingData, sizeof(rxMsg));
  if (rxMsg.cmd == CMD_EMERGENCY) emergencyStop = true;
  if (rxMsg.cmd == CMD_REQUEST_ANGLE || rxMsg.cmd == CMD_NONE) {
    referencia = rxMsg.setpoint * (PI / 180.0f);
    newAnglePending = true;
  }
  txMsg.angle_sensor = theta_actual * (180.0f / PI);
  esp_now_send(peerAddress, (uint8_t *)&txMsg, sizeof(txMsg));
}

void espnow_init() {
  WiFi.mode(WIFI_STA); esp_now_init();
  esp_now_register_recv_cb(OnDataRecv);
  esp_now_peer_info_t peerInfo = {};
  memcpy(peerInfo.peer_addr, peerAddress, 6);
  peerInfo.channel = 0; peerInfo.encrypt = false;
  esp_now_add_peer(&peerInfo);
}

// ─────────────────────────────────────────────────────────────────────────────
// SETUP
// ─────────────────────────────────────────────────────────────────────────────
void setup() {
  Serial.begin(115200);
  Wire.begin(21, 22); Wire.setClock(400000);
  if (!vl.begin()) { while (1) delay(1000); }
  setupMotor();
  espnow_init();
  vl.startRange();
  ultimoTiempo = millis();
  Serial.println("Sistema PD + Deadzone + ESP-NOW Listo.");
}

// ─────────────────────────────────────────────────────────────────────────────
// LOOP
// ─────────────────────────────────────────────────────────────────────────────
void loop() {
  uint32_t ahora = millis();
  if (ahora - ultimoTiempo < T_MS) return;
  float dt = (ahora - ultimoTiempo) / 1000.0f;
  ultimoTiempo = ahora;

  if (emergencyStop) { setMotor(0); return; }

  if (newAnglePending) {
    newAnglePending      = false;
    derivativaFiltrada   = 0.0f;
    errorAnterior        = 0.0f;
  }

  // ── SENSOR ──
  leerSensor();

  // ── CÁLCULO DE ÁNGULO ──
  float distancia = (filtered - ajuste_distancia < 0) ? 0.0f : filtered - ajuste_distancia;
  theta_actual = distancia / R_BRAZO + theta_offset;

  // ── CONTROLADOR PD + COMPENSACIÓN ──
  float errorActual    = referencia - theta_actual;
  float proporcional   = Kp * errorActual;
  derivativaFiltrada   = (Kd * N * (errorActual - errorAnterior) + derivativaFiltrada)
                         / (1.0f + N * dt);

  float u_calculada = proporcional + derivativaFiltrada;
  float u_final     = compensarDeadZone(u_calculada);

  errorAnterior = errorActual;

  int pwm = setMotor(u_final);

  // ── SERIAL PLOTTER ──
  Serial.print(millis());                                          Serial.print(" ");
  Serial.print("Referencia:");      Serial.print(referencia, 4);  Serial.print(" ");
  Serial.print("Angulo_Actual:");   Serial.print(theta_actual, 4);Serial.print(" ");
  Serial.print("Error:");           Serial.print(errorActual, 4); Serial.print(" ");
  Serial.print("Senal_Control_u:"); Serial.print(u_final, 4);     Serial.print(" ");
  Serial.print("PWM:");             Serial.println(pwm);
}