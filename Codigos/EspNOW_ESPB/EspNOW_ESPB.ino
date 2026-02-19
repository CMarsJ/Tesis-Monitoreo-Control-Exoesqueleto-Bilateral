#include <WiFi.h>
#include <esp_now.h>

float angle2 = 90.0;   // Ángulo que devolverá ESP B

// MAC de ESP A
uint8_t peerAddress[] = {0x78, 0x1C, 0x3C, 0x2B, 0xD5, 0xC0};

typedef struct __attribute__((packed)) {
  bool alerta;
  float angle;
} esp_message_t;

esp_message_t rxMsg;
esp_message_t txMsg;

// Callback de envío (API nueva Core 3.x)
void OnDataSent(const wifi_tx_info_t *info, esp_now_send_status_t status) {
  Serial.print("Respuesta enviada: ");
  Serial.println(status == ESP_NOW_SEND_SUCCESS ? "OK" : "FAIL");
}

// Callback de recepción (API nueva Core 3.x)
void OnDataRecv(const esp_now_recv_info_t *info,
                const uint8_t *incomingData,
                int len) {

  if (len != sizeof(esp_message_t)) {
    Serial.println("Tamaño incorrecto");
    return;
  }

  memcpy(&rxMsg, incomingData, sizeof(rxMsg));

  Serial.print("Ángulo recibido: ");
  Serial.println(rxMsg.angle);

  if (rxMsg.alerta) {
    Serial.println("Emergencia");
  }

  // Preparar respuesta
  txMsg.alerta = false;
  txMsg.angle = angle2;

  // Enviar respuesta a ESP A
  esp_err_t result = esp_now_send(peerAddress,
                                  (uint8_t *)&txMsg,
                                  sizeof(txMsg));

  if (result != ESP_OK) {
    Serial.println("Error enviando respuesta");
  }
}

void setup() {
  Serial.begin(115200);
  WiFi.mode(WIFI_STA);

  if (esp_now_init() != ESP_OK) {
    Serial.println("Error inicializando ESP-NOW");
    return;
  }

  // Registrar callbacks
  esp_now_register_recv_cb(OnDataRecv);
  esp_now_register_send_cb(OnDataSent);

  // Agregar peer
  esp_now_peer_info_t peerInfo = {};
  memcpy(peerInfo.peer_addr, peerAddress, 6);
  peerInfo.channel = 0;
  peerInfo.encrypt = false;

  if (esp_now_add_peer(&peerInfo) != ESP_OK) {
    Serial.println("Error agregando peer");
    return;
  }

  Serial.println("ESP B listo y esperando datos...");
}

void loop() {}
