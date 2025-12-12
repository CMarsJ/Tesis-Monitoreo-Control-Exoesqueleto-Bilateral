// === Librerías ==============================================================
#include <WiFi.h>
#include <WiFiClientSecure.h>
#include <PubSubClient.h>
#include "time.h"

// === Config WiFi ============================================================
const char* ssid = "FAMILIA_JEREZ";
const char* password = "Sarasofia2009";

// === Config MQTT (HiveMQ WebSocket TLS) =====================================
// Para WebSockets seguros en ESP32 se usa wss -> puerto 8884
const char* mqtt_server = "c178ec237d6346ae962b54e2b3bc490d.s1.eu.hivemq.cloud";
const int mqtt_port = 8884; // WebSocket seguro
const char* mqtt_user = "ESP32";
const char* mqtt_pass = "Juanesteban1";
const char* topic_pub = "sensor/data";

// === Certificado raíz (CA) ===================================================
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

// === Estructura moderna de medición ===============================
struct HandData {
  bool active;
  int thumb1, thumb2, thumb3;
  int finger1, finger2, finger3;
  int effort;
};

// === Clientes =====================================================
WiFiClientSecure wifiClient;
PubSubClient client(wifiClient);

// === NTP ===========================================================
const char* ntpServer = "pool.ntp.org";

String getTimestamp() {
  struct tm timeinfo;
  if (!getLocalTime(&timeinfo)) return "1970-01-01T00:00:00Z";

  char buffer[30];
  strftime(buffer, sizeof(buffer), "%Y-%m-%dT%H:%M:%SZ", &timeinfo);
  return String(buffer);
}

// === Envío optimizado =============================================
void sendData() {
  HandData left = { true, 10, 20, 30, 40, 50, 60, 70 };
  HandData right = { true, 12, 22, 32, 42, 52, 62, 72 };

  String json = "{";
  json += "\"timestamp\":\"" + getTimestamp() + "\",";

  json += "\"leftHand\":{";
  json += "\"active\":" + String(left.active ? "true" : "false") + ",";
  json += "\"angles\":{";
  json += "\"thumb1\":" + String(left.thumb1) + ",";
  json += "\"thumb2\":" + String(left.thumb2) + ",";
  json += "\"thumb3\":" + String(left.thumb3) + ",";
  json += "\"finger1\":" + String(left.finger1) + ",";
  json += "\"finger2\":" + String(left.finger2) + ",";
  json += "\"finger3\":" + String(left.finger3) + "},";
  json += "\"effort\":" + String(left.effort) + "},";

  json += "\"rightHand\":{";
  json += "\"active\":" + String(right.active ? "true" : "false") + ",";
  json += "\"angles\":{";
  json += "\"thumb1\":" + String(right.thumb1) + ",";
  json += "\"thumb2\":" + String(right.thumb2) + ",";
  json += "\"thumb3\":" + String(right.thumb3) + ",";
  json += "\"finger1\":" + String(right.finger1) + ",";
  json += "\"finger2\":" + String(right.finger2) + ",";
  json += "\"finger3\":" + String(right.finger3) + "},";
  json += "\"effort\":" + String(right.effort) + "}";

  json += "}";

  client.publish(topic_pub, json.c_str());
  Serial.println(json);
}

// === Reconexión ====================================================
void reconnect() {
  while (!client.connected()) {
    Serial.print("Conectando MQTT...");
    if (client.connect("ESP32", mqtt_user, mqtt_pass)) {
      Serial.println("OK");
    } else {
      Serial.println("Fallo, reintentando");
      delay(3000);
    }
  }
}

// === Setup =========================================================
void setup() {
  Serial.begin(115200);

  WiFi.begin(ssid, password);
  while (WiFi.status() != WL_CONNECTED) delay(200);

  configTime(-5 * 3600, 0, ntpServer);

  wifiClient.setCACert(root_ca);
  client.setServer(mqtt_server, mqtt_port);

  reconnect();
}

// === Loop ==========================================================
void loop() {
  if (!client.connected()) reconnect();
  client.loop();

  sendData();
  delay(1000);
}
