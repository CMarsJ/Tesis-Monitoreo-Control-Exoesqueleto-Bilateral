#include <WiFi.h>

void setup() {
  Serial.begin(115200);
  delay(2000);

  WiFi.mode(WIFI_STA);   // Inicializa WiFi correctamente
  delay(100);

  String mac = WiFi.macAddress();

  Serial.print("MAC Address: ");
  Serial.println(mac);
}

void loop() {}

