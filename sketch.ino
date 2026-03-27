#include <WiFi.h>
#include <WiFiClientSecure.h>
#include <PubSubClient.h>
#include <ArduinoJson.h>

// --- CONFIGURAÇÃO WIFI E MQTT ---
const char* ssid = "Wokwi-GUEST";
const char* password = "";
const char* mqtt_server = ""; 
const int mqtt_port = 8883;
const char* mqtt_user = ""; 
const char* mqtt_pass = "";   

// --- PINOS ---
const int PIN_VOLANTE = 34; // Potenciômetro 1
const int PIN_ACCEL   = 35; // Potenciômetro 2
const int PIN_BRAKE   = 32; // Potenciômetro 3
const int PIN_JOY_X   = 33; // Joystick X
const int PIN_JOY_Y   = 25; // Joystick Y
const int PIN_BUZZER  = 13; 
const int PIN_LED     = 2;  

WiFiClientSecure espClient;
PubSubClient client(espClient);

unsigned long lastMsg = 0;
bool alertaAtivo = false;
String gear = "N";

void setup_wifi() {
  delay(10);
  Serial.println();
  Serial.print("Conectando em ");
  Serial.println(ssid);

  WiFi.mode(WIFI_STA);
  WiFi.begin(ssid, password);

  while (WiFi.status() != WL_CONNECTED) {
    delay(500);
    Serial.print(".");
  }

  randomSeed(micros());
  Serial.println("");
  Serial.println("WiFi conectado");
}

void callback(char* topic, byte* payload, unsigned int length) {
  String message;
  for (int i = 0; i < length; i++) message += (char)payload[i];
  if (message == "reset") { alertaAtivo = false; digitalWrite(PIN_BUZZER, LOW); }
  else if (message == "emergencia") { alertaAtivo = true; }
}

void reconnect() {
  while (!client.connected()) {
    Serial.print("MQTT Connect...");
    String clientId = "ESP32-Car-" + String(random(0xffff), HEX);
    if (client.connect(clientId.c_str(), mqtt_user, mqtt_pass)) {
      client.subscribe("uepa/dupla1/comandos");
      Serial.println("OK");
    } else { delay(2000); }
  }
}

void setup() {
  pinMode(PIN_LED, OUTPUT);
  pinMode(PIN_BUZZER, OUTPUT);
  Serial.begin(115200);
  setup_wifi();
  espClient.setInsecure(); 
  client.setServer(mqtt_server, mqtt_port);
  client.setCallback(callback);
}

void loop() {
  if (!client.connected()) reconnect();
  client.loop();

  unsigned long now = millis();
  if (now - lastMsg > 200) { // INTERVALO REDUZIDO PARA 200ms
    lastMsg = now;

    // Leitura dos Sensores
    int valVolante = analogRead(PIN_VOLANTE);
    int valAccel   = analogRead(PIN_ACCEL);
    int valBrake   = analogRead(PIN_BRAKE);
    int joyX       = analogRead(PIN_JOY_X);
    int joyY       = analogRead(PIN_JOY_Y);

    float angle = map(valVolante, 0, 4095, -180, 180);
    int accel   = map(valAccel, 0, 4095, 0, 100);
    int brake   = map(valBrake, 0, 4095, 0, 100);

    // Lógica simples de Marchas usando Joystick Y
    if (joyY < 500) gear = "R";
    else if (joyY > 3500) gear = "D";
    else gear = "N";

    // Simulação de Velocidade (baseada no acelerador e marcha)
    static float speed = 0;
    if (gear == "D") speed += (accel * 0.05) - (brake * 0.1);
    else if (gear == "R") speed -= (accel * 0.02) - (brake * 0.1);
    
    if (speed < 0 && gear != "R") speed = 0;
    if (speed > 220) speed = 220;

    // Alerta de Curva Perigosa
    if (abs(angle) > 150 && speed > 80) alertaAtivo = true;

    if (alertaAtivo) {
      digitalWrite(PIN_BUZZER, HIGH);
      digitalWrite(PIN_LED, !digitalRead(PIN_LED));
    } else {
      digitalWrite(PIN_BUZZER, LOW);
      digitalWrite(PIN_LED, HIGH);
    }

    // Criar JSON
    StaticJsonDocument<256> doc;
    doc["volante"] = (int)angle;
    doc["velocidade"] = (int)abs(speed);
    doc["accel"] = accel;
    doc["brake"] = brake;
    doc["gear"] = gear;
    doc["alerta"] = alertaAtivo;

    char buffer[256];
    serializeJson(doc, buffer);
    client.publish("uepa/dupla1/telemetria", buffer);
  }
}
