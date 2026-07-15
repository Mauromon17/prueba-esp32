#include <WiFi.h>
#include <HTTPClient.h>
#include <ArduinoJson.h>

// ========== CONFIGURACIÓN WiFi ==========
const char* ssid = "TU_SSID";              // Cambiar: nombre de tu WiFi
const char* password = "TU_PASSWORD";      // Cambiar: contraseña WiFi

// ========== CONFIGURACIÓN SERVIDOR ==========
const char* serverURL = "https://prueba-esp32.vercel.app/api/lecturas";

// ========== CONFIGURACIÓN SENSORES ==========
const int SENSOR_PIN = 34;                 // Pin donde conectar sensor analógico
const int SENSOR_ID = 1;                   // ID único del sensor
const unsigned long INTERVAL_LECTURAS = 10000;  // Intervalo en ms (10 segundos)

// Variables globales
unsigned long lastReadTime = 0;
WiFiClientSecure *client = nullptr;

void setup() {
  Serial.begin(115200);
  delay(100);
  
  Serial.println("\n\n");
  Serial.println("=== ESP32 Iniciando ===");
  Serial.println("Conectando a WiFi...");
  
  connectToWiFi();
  
  Serial.println("Setup completado");
}

void loop() {
  // Verificar conexión WiFi
  if (WiFi.status() != WL_CONNECTED) {
    Serial.println("WiFi desconectado, reconectando...");
    connectToWiFi();
  }
  
  // Enviar lectura en intervalo configurado
  if (millis() - lastReadTime >= INTERVAL_LECTURAS) {
    lastReadTime = millis();
    enviarLectura();
  }
  
  delay(1000);
}

// ========== FUNCIONES DE WIFI ==========
void connectToWiFi() {
  WiFi.mode(WIFI_STA);
  WiFi.begin(ssid, password);
  
  int intentos = 0;
  while (WiFi.status() != WL_CONNECTED && intentos < 20) {
    delay(500);
    Serial.print(".");
    intentos++;
  }
  
  if (WiFi.status() == WL_CONNECTED) {
    Serial.println("\nWiFi conectado!");
    Serial.print("IP: ");
    Serial.println(WiFi.localIP());
  } else {
    Serial.println("\nError: No se pudo conectar a WiFi");
  }
}

// ========== LECTURA DE SENSORES ==========
int leerSensor() {
  // Opción 1: Lectura analógica real
  int valor = analogRead(SENSOR_PIN);
  
  // Opción 2: Descomentar para simular lecturas (sin hardware)
  // int valor = random(0, 4095);
  
  return valor;
}

// ========== ENVÍO DE DATOS A VERCEL ==========
void enviarLectura() {
  if (WiFi.status() != WL_CONNECTED) {
    Serial.println("WiFi no disponible");
    return;
  }
  
  // Leer valor del sensor
  int valorSensor = leerSensor();
  
  // Crear cliente HTTPS
  if (!client) {
    client = new WiFiClientSecure();
    client->setInsecure();  // Para desarrollo (sin verificación SSL)
  }
  
  HTTPClient https;
  
  // Conectar al servidor
  if (!https.begin(*client, serverURL)) {
    Serial.println("Error: No se pudo conectar al servidor");
    return;
  }
  
  // Configurar headers
  https.addHeader("Content-Type", "application/json");
  
  // Crear JSON con los datos
  StaticJsonDocument<200> doc;
  doc["sensor_id"] = SENSOR_ID;
  doc["valor"] = valorSensor;
  
  String payload;
  serializeJson(doc, payload);
  
  Serial.print("Enviando: ");
  Serial.println(payload);
  
  // Enviar POST
  int httpCode = https.POST(payload);
  
  // Procesar respuesta
  if (httpCode > 0) {
    Serial.print("HTTP Response: ");
    Serial.println(httpCode);
    
    if (httpCode == HTTP_CODE_OK) {
      String response = https.getString();
      Serial.print("Respuesta: ");
      Serial.println(response);
    }
  } else {
    Serial.print("Error HTTP: ");
    Serial.println(https.errorToString(httpCode));
  }
  
  https.end();
}
