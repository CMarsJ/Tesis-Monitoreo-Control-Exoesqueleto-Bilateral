#include <WiFi.h>
#include <WiFiClientSecure.h>
#include <PubSubClient.h>

// -----------------------------------------------------------------------------
// CONFIGURACIÓN WIFI
// -----------------------------------------------------------------------------
const char* ssid     = "FAMILIA_JEREZ";
const char* password = "Sarasofia2009";

// -----------------------------------------------------------------------------
// CONFIGURACIÓN MQTT (HiveMQ Cloud)
// -----------------------------------------------------------------------------
const char* mqtt_server = "7e8350d563654f49b9e95c47ac4bbb21.s1.eu.hivemq.cloud"; 
const int   mqtt_port   = 8883;

const char* mqtt_user = "Monitoreo";
const char* mqtt_pass = "Nosemeolvida1";

// -----------------------------------------------------------------------------
// TOPICOS MQTT
// -----------------------------------------------------------------------------
const char* TOPIC_CONTROL = "esp32/control";
const char* TOPIC_DATA    = "esp32/data";

// -----------------------------------------------------------------------------
// CERTIFICADO TLS ROOT
// -----------------------------------------------------------------------------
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

// -----------------------------------------------------------------------------
// OBJETOS
// -----------------------------------------------------------------------------
WiFiClientSecure wifiClient;
PubSubClient client(wifiClient);

// -----------------------------------------------------------------------------
// PINES ADC (POTENCIÓMETROS)
// -----------------------------------------------------------------------------
#define POT1 34
#define POT2 35
#define POT3 32

bool enviarDatos = false;

// -----------------------------------------------------------------------------
// ESCALAR 0–4095 → 0–90°
// -----------------------------------------------------------------------------
int escalarVoltaje(int lecturaRAW) {
  lecturaRAW = constrain(lecturaRAW, 0, 4095);
  return (int)((lecturaRAW / 4095.0) * 90.0);
}

// -----------------------------------------------------------------------------
// LECTURA SUAVIZADA (PROMEDIO)
// -----------------------------------------------------------------------------
int leerSuavizado(int pin) {
  long suma = 0;
  for (int i = 0; i < 10; i++) {
    suma += analogRead(pin);
    delay(2);
  }
  return suma / 10;
}

// -----------------------------------------------------------------------------
// CALLBACK MQTT (start / stop)
// -----------------------------------------------------------------------------
void mqttCallback(char* topic, byte* payload, unsigned int length) {
  String msg = "";
  for (int i = 0; i < length; i++) msg += (char)payload[i];

  if (msg == "start") enviarDatos = true;
  if (msg == "stop")  enviarDatos = false;

  Serial.println("Control recibido: " + msg);
}

// -----------------------------------------------------------------------------
// WIFI
// -----------------------------------------------------------------------------
void conectarWiFi() {
  WiFi.begin(ssid, password);
  Serial.print("Conectando");

  while (WiFi.status() != WL_CONNECTED) {
    delay(300);
    Serial.print(".");
  }

  Serial.println("\nWiFi conectado!");
}

// -----------------------------------------------------------------------------
// MQTT
// -----------------------------------------------------------------------------
void conectarMQTT() {
  while (!client.connected()) {
    Serial.print("Conectando a HiveMQ... ");

    if (client.connect("ESP32_Client", mqtt_user, mqtt_pass)) {
      Serial.println("OK");
      client.subscribe(TOPIC_CONTROL);
    } else {
      Serial.print("Fallo: ");
      Serial.println(client.state());
      delay(2000);
    }
  }
}

// -----------------------------------------------------------------------------
// SETUP
// -----------------------------------------------------------------------------
void setup() {
  Serial.begin(115200);

  pinMode(POT1, INPUT);
  pinMode(POT2, INPUT);
  pinMode(POT3, INPUT);

  conectarWiFi();

  wifiClient.setCACert(root_ca);
  client.setServer(mqtt_server, mqtt_port);
  client.setCallback(mqttCallback);

  conectarMQTT();
}

// -----------------------------------------------------------------------------
// LOOP PRINCIPAL
// -----------------------------------------------------------------------------
void loop() {
  if (!client.connected()) conectarMQTT();
  client.loop();

  if (enviarDatos) {

    // Lectura suave de potenciómetros
    int r1 = leerSuavizado(POT1);
    int r2 = leerSuavizado(POT2);
    int r3 = leerSuavizado(POT3);

    // Conversión 0–90°
    int ang1 = escalarVoltaje(r1);
    int ang2 = escalarVoltaje(r2);

    // Construcción del JSON EXACTO solicitado
    char json[256];
    snprintf(json, sizeof(json),
      "{"
      "\"leftHand\":{"
      "  \"active\":true,"
      "  \"mcp_finger\":45,"
      "  \"mcp_thumb\":30,"
      "  \"effort\":0.8"
      "},"
      "\"rightHand\":{"
      "  \"active\":true,"
      "  \"mcp_finger\":%d,"
      "  \"mcp_thumb\":%d,"
      "  \"effort\":0.6"
      "},"
      "\"timestamp\":\"%lu\""
      "}",
      ang1, ang2, millis()
    );

    client.publish(TOPIC_DATA, json);

    Serial.print("Enviado: ");
    Serial.println(json);

    delay(300); // Menos frecuencia
  }
}
