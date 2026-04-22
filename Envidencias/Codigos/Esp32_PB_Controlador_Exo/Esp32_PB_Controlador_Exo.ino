// =============================================================================
// ESP32 - CONTROLADOR P (PROPORCIONAL) CON COMPENSACIÓN DE DEADZONE
// =============================================================================

#include <Wire.h>
#include <WiFi.h>
#include <esp_now.h>
#include <math.h>
#include "Adafruit_VL6180X.h"

Adafruit_VL6180X vl;

// [ESP-NOW] ESTRUCTURAS Y CONFIGURACIÓN (Sin cambios)
enum CmdType : uint8_t { CMD_NONE = 0, CMD_REQUEST_ANGLE, CMD_EMERGENCY };
typedef struct __attribute__((packed)) {
  CmdType  cmd;
  float    setpoint;
  float    angle_sensor;
  uint32_t timestamp;
} esp_message_t;

esp_message_t rxMsg, txMsg;
uint8_t peerAddress[] = {0xF4, 0x2D, 0xC9, 0x65, 0x0C, 0xDC};

// ---------------- PINES Y PWM ----------------
const int AIN1 = 26, AIN2 = 27, PWMA = 25, STBY = 32;
const int pwmFreq = 6000, pwmResolution = 8, pwmChannel = 0;

// ---------------- TIEMPO Y SISTEMA ----------------
const uint32_t T_MS = 100;
uint32_t ultimoTiempo = 0;
const float V_ALIM = 12.0, R_BRAZO = 43.0, theta_offset = 0.0, ajuste_distancia = 14;

// ---------------- CONTROLADOR P Y DEADZONE ----------------
float Kp = 26.0; 
const float DEADZONE = 2.0; // Los 2V que mencionaste

float errorActual = 0.0f, referencia = 0.0f, theta_actual = 0.0f;
float filtered = -1;
volatile bool emergencyStop = false, newAnglePending = false;
bool lecturaEnCurso = false;

// ── FUNCIÓN DE COMPENSACIÓN DE DEADZONE ──────────────────────────────────────
float compensarDeadZone(float u) {
  if (abs(u) < 0.2) return 0; // Umbral mínimo para evitar ruido
  if (u > 0) return u + DEADZONE;
  else       return u - DEADZONE; 
}

// [FUNCIONES MOTOR]
void setupMotor() {
  pinMode(AIN1, OUTPUT); pinMode(AIN2, OUTPUT); pinMode(STBY, OUTPUT);
  ledcAttachChannel(PWMA, pwmFreq, pwmResolution, pwmChannel);
  ledcWrite(PWMA, 0); digitalWrite(STBY, HIGH);
}

int setMotor(float u) {
  int pwm = (int)(abs(u) / V_ALIM * 255.0);
  pwm = constrain(pwm, 0, 255);
  if (u > 0) { digitalWrite(AIN1, LOW);  digitalWrite(AIN2, HIGH); }
  else if (u < 0) { digitalWrite(AIN1, HIGH); digitalWrite(AIN2, LOW);  }
  else { digitalWrite(AIN1, LOW);  digitalWrite(AIN2, LOW);  }
  ledcWrite(PWMA, pwm);
  return pwm;
}

// [ESP-NOW CALLBACKS - INTACTOS]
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

void setup() {
  Serial.begin(115200); Wire.begin(21, 22); Wire.setClock(400000);
  if (!vl.begin()) { while (1) delay(1000); }
  setupMotor(); espnow_init();
  vl.startRange(); lecturaEnCurso = true; ultimoTiempo = millis();
}

void loop() {
  uint32_t ahora = millis();
  if (ahora - ultimoTiempo < T_MS) return;
  ultimoTiempo = ahora;

  if (emergencyStop) { setMotor(0); return; }

  // [LECTURA SENSOR - INTACTA]
  if (lecturaEnCurso) {
    const int N_MUESTRAS = 7; uint8_t muestras[N_MUESTRAS]; int count = 0;
    for (int i = 0; i < N_MUESTRAS; i++) {
      uint32_t t0 = millis();
      while (!vl.isRangeComplete()) { if (millis() - t0 > 10) break; }
      uint8_t r_raw = vl.readRangeResult();
      if (vl.readRangeStatus() == VL6180X_ERROR_NONE) { muestras[count++] = r_raw; }
      vl.startRange();
    }
    if (count > 2) {
      for (int i = 0; i < count - 1; i++)
        for (int j = i + 1; j < count; j++)
          if (muestras[j] < muestras[i]) { uint8_t t = muestras[i]; muestras[i] = muestras[j]; muestras[j] = t; }
      int med = muestras[count / 2];
      const float alpha_meas = 0.05f;
      if (filtered < 0) filtered = med;
      filtered = filtered + alpha_meas * (med - filtered);
    }
    lecturaEnCurso = false;
  }
  vl.startRange(); lecturaEnCurso = true;

  // ===== CÁLCULO DE ÁNGULO =====
  float distancia = (filtered - ajuste_distancia < 0) ? 0.0f : filtered - ajuste_distancia;
  theta_actual = distancia / R_BRAZO + theta_offset;

  // ===== CONTROLADOR P + COMPENSACIÓN =====
  errorActual = referencia - theta_actual;
  
  float u_calculada = Kp * errorActual;           // Señal P pura
  float u_final = compensarDeadZone(u_calculada); // Le sumamos los 2V de empuje

  int pwm = setMotor(u_final);

  // ===== SERIAL PLOTTER =====
  Serial.print(millis());   Serial.print(" ");
  Serial.print("Referencia:");      Serial.print(referencia, 4);   Serial.print(" ");
  Serial.print("Angulo_Actual:");   Serial.print(theta_actual, 4); Serial.print(" ");
  Serial.print("Error:");           Serial.print(errorActual, 4);  Serial.print(" ");
  Serial.print("Senal_Control_u:"); Serial.print(u_final, 4);      Serial.print(" ");
  Serial.print("PWM:");             Serial.println(pwm);
}

void espnow_init() {
  WiFi.mode(WIFI_STA); esp_now_init();
  esp_now_register_recv_cb(OnDataRecv);
  esp_now_peer_info_t peerInfo = {};
  memcpy(peerInfo.peer_addr, peerAddress, 6);
  peerInfo.channel = 0; peerInfo.encrypt = false;
  esp_now_add_peer(&peerInfo);
}