// =============================================================================
// ESP32 - CONTROLADOR PD + PLANTA DISCRETA + COMUNICACIÓN ESP-NOW
// Recibe ángulo de referencia por ESP-NOW. Solo acepta uno nuevo cuando
// la planta simulada ya tiene bajo porcentaje de error (sistema estabilizado).
// Mientras tanto, responde siempre con el ángulo actual de la planta (y).
// Struct sincronizado con ESP-A (IMU/BLE). Total: 13 bytes por paquete.
// =============================================================================

#include <WiFi.h>
#include <esp_now.h>
#include <math.h>

// ─────────────────────────────────────────────────────────────────────────────
// STRUCT COMPARTIDO — debe ser IDÉNTICO en ambos ESP32
//   ESP-A envía:  cmd + setpoint (ángulo IMU) + angle_sensor=0 + timestamp
//   ESP-B envía:  cmd + setpoint=0 + angle_sensor (ángulo planta y) + timestamp
// ─────────────────────────────────────────────────────────────────────────────
enum CmdType : uint8_t {
  CMD_NONE = 0,
  CMD_REQUEST_ANGLE,
  CMD_EMERGENCY
};

typedef struct __attribute__((packed)) {
  CmdType  cmd;           // 1 byte  — tipo de comando
  float    setpoint;      // 4 bytes — ángulo de referencia (lo pone ESP-A)
  float    angle_sensor;  // 4 bytes — ángulo de la planta  (lo pone ESP-B)
  uint32_t timestamp;     // 4 bytes — marca de tiempo para latencia
} esp_message_t;          // TOTAL: 13 bytes ← igual que ESP-A

esp_message_t rxMsg;
esp_message_t txMsg;

// ─────────────────────────────────────────────────────────────────────────────
// MAC DEL ESP-A (IMU/BLE) — ajusta si cambia
// ─────────────────────────────────────────────────────────────────────────────
uint8_t peerAddress[] = {0xF4, 0x2D, 0xC9, 0x65, 0x0C, 0xDC};

// ─────────────────────────────────────────────────────────────────────────────
// PARÁMETROS DEL CONTROLADOR PD
// ─────────────────────────────────────────────────────────────────────────────
//const float P  = 59.6916f;
const float P  = 350.6916f;
const float D  = 62.4361f;
//const float D  = 59.7f;
const float N  = 3.0f;
const float Ts = 0.1f;   // 100 ms

// Umbral de estabilidad: cuando |e/r|*100 < este valor, acepta nuevo ángulo
const float UMBRAL_ERROR_PCT = 5.0f;
// Umbral absoluto para referencias cercanas a 0 (evita división por cero)
const float UMBRAL_ERROR_ABS = 0.5f;   // grados

// ─────────────────────────────────────────────────────────────────────────────
// VARIABLES DE ESTADO DEL CONTROLADOR Y LA PLANTA
// ─────────────────────────────────────────────────────────────────────────────
float y      = 0.0f, y_prev1 = 0.0f, y_prev2 = 0.0f;
float u      = 0.0f, u_prev1 = 0.0f, u_prev2 = 0.0f;
float e      = 0.0f, e_prev1 = 0.0f;
float r      = 0.0f;
float filtro_D = 0.0f;

// ─────────────────────────────────────────────────────────────────────────────
// FLAGS DE COORDINACIÓN (volatile: callback WiFi ≠ loop principal)
// ─────────────────────────────────────────────────────────────────────────────
volatile bool  waitingForStability = false;
volatile bool  newAnglePending     = false;
volatile float pendingAngle        = 0.0f;
volatile bool  emergencyStop       = false;

// ─────────────────────────────────────────────────────────────────────────────
// TEMPORIZACIÓN
// ─────────────────────────────────────────────────────────────────────────────
unsigned long lastControlMillis = 0;

// =============================================================================
// CALLBACKS ESP-NOW
// =============================================================================
void OnDataSent(const wifi_tx_info_t *info, esp_now_send_status_t status) {
  // Descomenta para depurar envíos:
  // Serial.println(status == ESP_NOW_SEND_SUCCESS ? "TX OK" : "TX FAIL");
}

void OnDataRecv(const esp_now_recv_info_t *info,
                const uint8_t *incomingData,
                int len) {

  if (len != sizeof(esp_message_t)) {
    // Si ves este mensaje, revisa que el struct sea idéntico en ambos lados
    Serial.printf("[ESP-NOW] Tamaño incorrecto: recibí %d bytes, esperaba %d\n",
                  len, (int)sizeof(esp_message_t));
    return;
  }

  memcpy(&rxMsg, incomingData, sizeof(rxMsg));
  //Serial.printf("[ESP-NOW] Latencia aprox: %.2f ms\n", rxMsg.timestamp / 1000.0f);

  // ── Emergencia ───────────────────────────────────────────────────────────
  if (rxMsg.cmd == CMD_EMERGENCY) {
    emergencyStop = true;
    Serial.println("[EMERGENCIA] Señal recibida — sistema detenido.");
  }

  // ── Lógica de aceptación del nuevo setpoint ──────────────────────────────
  if (rxMsg.cmd == CMD_REQUEST_ANGLE || rxMsg.cmd == CMD_NONE) {

    if (!waitingForStability) {
      // Planta estable → acepta el ángulo que mandó el guante (IMU)
      pendingAngle    = rxMsg.setpoint;   // ← campo correcto del ESP-A
      newAnglePending = true;
      //Serial.printf("[CTRL] Nuevo setpoint en cola: %.2f°\n", rxMsg.setpoint);
    } else {
      // Planta convergiendo → ignora el nuevo ángulo
      float errorPct = (fabsf(r) > UMBRAL_ERROR_ABS)
                         ? (fabsf(e) / fabsf(r)) * 100.0f
                         : fabsf(e);
      //Serial.printf("[CTRL] Setpoint %.2f° ignorado (error actual: %.2f%%, esperando <%.1f%%)\n",
      //              ,rxMsg.setpoint, errorPct, UMBRAL_ERROR_PCT);
    }
  }

  // ── Responde SIEMPRE con el ángulo actual de la planta simulada ───────────
  txMsg.cmd          = CMD_NONE;
  txMsg.setpoint     = 0.0f;      // ESP-B no inicia setpoints
  txMsg.angle_sensor = y*(180.0 / PI);         // ← posición actual de la planta
  txMsg.timestamp    = rxMsg.timestamp;  // devuelve timestamp para calcular RTT

  esp_err_t res = esp_now_send(peerAddress, (uint8_t *)&txMsg, sizeof(txMsg));
  if (res != ESP_OK) Serial.println("[ESP-NOW] Error al enviar respuesta.");
}

// =============================================================================
// SETUP
// =============================================================================
void setup() {
  Serial.begin(115200);

  WiFi.mode(WIFI_STA);

  if (esp_now_init() != ESP_OK) {
    Serial.println("[ERROR] ESP-NOW no inicializó. Reinicia el ESP32.");
    while (true);
  }

  esp_now_register_recv_cb(OnDataRecv);
  esp_now_register_send_cb(OnDataSent);

  esp_now_peer_info_t peerInfo = {};
  memcpy(peerInfo.peer_addr, peerAddress, 6);
  peerInfo.channel = 0;
  peerInfo.encrypt = false;

  if (esp_now_add_peer(&peerInfo) != ESP_OK) {
    Serial.println("[ERROR] No se pudo agregar el peer. Revisa la MAC.");
    while (true);
  }

  // Tamaño del struct en bytes (útil para verificar que compile igual en ambos lados)
  Serial.printf("[INFO] sizeof(esp_message_t) = %d bytes\n", (int)sizeof(esp_message_t));

  Serial.println("Min,Max,Referencia,Posicion_Planta");
  Serial.println("[SISTEMA] Listo. Esperando ángulo de ESP-A por ESP-NOW...");
}

// =============================================================================
// LOOP — ciclo de control cada Ts = 100 ms
// =============================================================================
void loop() {

  unsigned long now = millis();
  if (now - lastControlMillis < 100) return;
  lastControlMillis = now;

  // ── Emergencia ─────────────────────────────────────────────────────────────
  if (emergencyStop) {
    u = 0.0f;
    Serial.println("[EMERGENCIA] Controlador detenido. Resetea para continuar.");
    return;
  }

  // ── Aplica el ángulo pendiente si llegó uno nuevo ─────────────────────────
  if (newAnglePending) {
    r               = pendingAngle*(PI / 180.0);
    newAnglePending = false;
    waitingForStability = true;

    // Reset del filtro derivativo: evita pico brusco al cambiar referencia
    filtro_D = 0.0f;
    e_prev1  = 0.0f;
    //Serial.printf("[CTRL] Referencia actualizada → r = %.2f°\n", r);
  }

  // ── 1. Error ───────────────────────────────────────────────────────────────
  e = r - y;

  // ── 2. Controlador PD con filtro derivativo ────────────────────────────────
  float termino_P = P * e;
  filtro_D = (D * N * (e - e_prev1) + filtro_D) / (1.0f + N * Ts);
  u = termino_P + filtro_D;

  // Saturación ±12 V
  u = constrain(u, -12.0f, 12.0f);

  // ── 3. Planta discreta ─────────────────────────────────────────────────────
  // y[k] = 1.873·y[k-1] − 0.873·y[k-2] + 0.0000449·u[k-1] + 0.0000420·u[k-2]
  y = (1.873f    * y_prev1) - (0.873f    * y_prev2)
    + (0.0000449f * u_prev1) + (0.0000420f * u_prev2);

  // ── 4. Actualizar memorias ─────────────────────────────────────────────────
  y_prev2 = y_prev1;  y_prev1 = y;
  u_prev2 = u_prev1;  u_prev1 = u;
  e_prev1 = e;

  // ── 5. Verificar estabilidad ───────────────────────────────────────────────
  if (waitingForStability) {
    bool estable;
    if (fabsf(r) > UMBRAL_ERROR_ABS) {
      estable = ((fabsf(e) / fabsf(r)) * 100.0f) < UMBRAL_ERROR_PCT;
    } else {
      estable = fabsf(e) < UMBRAL_ERROR_ABS;
    }

    if (estable) {
      waitingForStability = false;
      //Serial.println("[CTRL] Sistema estabilizado — listo para nuevo ángulo.");
    }
  }

  // ── 6. Serial Plotter (siempre activo) ────────────────────────────────────
  //Serial.print(-5.0f);  Serial.print(" ");   // límite inferior del plotter
  //Serial.print(95.0f);  Serial.print(" ");   // límite superior (rango 0–90°)
  Serial.print(millis());      Serial.print(" ");
  Serial.print(r);      Serial.print(" ");   // referencia (setpoint del guante)
  Serial.println(y);                         // posición actual de la planta
}