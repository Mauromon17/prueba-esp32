#include <WiFi.h>
#include <HTTPClient.h>
#include <WiFiClientSecure.h>
#include <ArduinoJson.h>
#include <esp_task_wdt.h>
#include <CSE_ArduinoRS485.h>   // Dependencia de CSE_ModbusRTU (interfaz RS-485)
#include <CSE_ModbusRTU.h>      // Librería "CSE_ModbusRTU" (CIRCUITSTATE)

// ========== CONFIGURACIÓN WiFi ==========
const char* ssid = "Totalplay-4EB3";              // Cambiar: nombre de tu WiFi
const char* password = "4EB3EAEA8jTFZqaV";      // Cambiar: contraseña WiFi

// ========== CONFIGURACIÓN SERVIDOR ==========
const char* serverURL = "https://prueba-esp32.vercel.app/api/lecturas";
const int SENSOR_ID = 1;                   // ID único de este dispositivo (para el backend)

// ========== CONFIGURACIÓN DE MONITOREO DE VÁLVULAS ==========
// Este sistema monitorea válvulas ON/OFF: detecta cuándo cada una ABRE y CIERRA,
// cronometra el tiempo de apertura y estima el líquido liberado (tiempo × caudal).
//
// El PLC expone el estado de las válvulas en los BITS de UN registro D:
//   bit 0 -> válvula 0, bit 1 -> válvula 1, ... (1 = abierta, 0 = cerrada)
const uint16_t REG_ESTADO_VALVULAS = 100;  // Registro D del PLC con los bits de estado (D100)

// Cada cuánto se sondea el estado (ms). Debe ser corto para no perder aperturas breves.
const unsigned long INTERVAL_SONDEO = 200;

// --- Definición de las válvulas (EJEMPLO parametrizable: ajusta a tu instalación) ---
// Cada válvula: nombre + caudal en litros por minuto (L/min) cuando está abierta.
// El índice en el array = número de bit en el registro D (válvula 0 = bit 0, etc.).
struct Valvula {
  const char* nombre;      // Nombre legible (aparece en los reportes)
  float caudal_lpm;        // Caudal en L/min con la válvula abierta (para estimar volumen)
};

Valvula valvulas[] = {
  { "Valvula_1", 12.0 },   // bit 0
  { "Valvula_2", 8.5  },   // bit 1
  { "Valvula_3", 20.0 },   // bit 2
  { "Valvula_4", 5.0  },   // bit 3
};
const int NUM_VALVULAS = sizeof(valvulas) / sizeof(valvulas[0]);

// ========== CONFIGURACIÓN MODBUS / PLC (WS7020R) ==========
// --- Cableado MAX3485 <-> ESP32 ---
//   MAX3485 RO  -> GPIO 16 (RX2)     datos que llegan del PLC
//   MAX3485 DI  -> GPIO 17 (TX2)     datos que salen al PLC
//   MAX3485 DE+RE (unidos) -> GPIO 4  control TX/RX (lo gestiona la librería)
//   MAX3485 VCC -> 3.3V   |  GND -> GND   |  A/B -> A/B del PLC (+ GND común)
#define RS485_RX_PIN   16          // GPIO conectado a RO del MAX3485
#define RS485_TX_PIN   17          // GPIO conectado a DI del MAX3485
#define RS485_DE_PIN   4           // GPIO conectado a DE+RE (unidos) del MAX3485
#define RS485_SERIAL   Serial2     // Puerto hardware serie usado para RS-485

// --- Parámetros serie: DEBEN COINCIDIR EXACTO con la config Modbus del PLC ---
// Modbus-RTU estándar usa 8N1. El WS7020R por defecto trae 19200,7,E,1 en modo
// programación, pero al ponerlo en Modbus-RTU (registro D8400) puedes elegir 8N1.
const long   MODBUS_BAUD   = 9600;         // 9600 | 19200 | 38400 ...
const int    MODBUS_CONFIG = SERIAL_8N1;   // 8N1 recomendado (o SERIAL_7E1 para el default del PLC)
const uint8_t PLC_SLAVE_ID = 1;            // Slave ID del PLC (registro D8414 del WS7020R, rango 1-247)

// Nota mapeo WS7020R: los registros D se leen como holding registers Modbus
// empezando en 0 (D0 -> 0x0000, D100 -> 0x0064). Función 03 (Read Holding Registers).

// --- Modo simulación (sin hardware) ---
// true  = NO usa Modbus; simula válvulas abriendo/cerrando (para probar sin PLC).
// false = lectura Modbus real del PLC.
// ⚠️ Cambiar a false cuando tengas el MAX3485 y el PLC conectados.
#define MODO_SIMULACION true

// Variables globales
WiFiClientSecure client;

// --- Modbus (CSE_ModbusRTU) ---
// RS485Class(HardwareSerial&, dePin, rePin, txPin). DE y RE van al MISMO pin (GPIO 4).
RS485Class RS485(RS485_SERIAL, RS485_DE_PIN, RS485_DE_PIN, RS485_TX_PIN);
// Nodo Modbus RTU sobre esa interfaz. El 2º parámetro es la dirección propia del nodo (no importa en master).
CSE_ModbusRTU modbusRTU(&RS485, 0x01, "esp32");
// Cliente Modbus (el "master" que pide datos al PLC).
CSE_ModbusRTU_Client modbusRTUClient(modbusRTU, "esp32Client");

// --- Estado de cronometraje por válvula ---
bool          valvulaAbierta[16] = { false };  // ¿está abierta ahora? (estado previo)
unsigned long valvulaInicioMs[16] = { 0 };     // millis() del momento en que abrió
unsigned long lastSondeoMs = 0;                // último sondeo

void setup() {
  Serial.begin(115200);
  delay(100);
  
  Serial.println("\n\n");
  Serial.println("=== ESP32 Iniciando ===");
  Serial.println("Inicializando Watchdog...");
  
  // Inicializar Watchdog (60 segundos de timeout)
  esp_task_wdt_config_t wdt_config = {
    .timeout_ms = 60000,
    .idle_core_mask = 0,
    .trigger_panic = true
  };
  esp_task_wdt_init(&wdt_config);
  esp_task_wdt_add(NULL);  // Agregar task actual (loop)
  Serial.println("Watchdog activo: 60 segundos");
  
  Serial.println("Conectando a WiFi...");
  connectToWiFi();

#if MODO_SIMULACION
  Serial.println(">>> MODO SIMULACION ACTIVO: se enviaran valores falsos, sin usar el PLC <<<");
  randomSeed(esp_random());  // Semilla para valores aleatorios variados
#else
  // Inicializar Modbus sobre el MAX3485 (Serial2 del ESP32)
  Serial.println("Inicializando Modbus RS-485...");
  RS485_SERIAL.begin(MODBUS_BAUD, MODBUS_CONFIG, RS485_RX_PIN, RS485_TX_PIN);
  RS485.begin();                                  // Inicializa la interfaz RS-485 (pin DE/RE)
  modbusRTUClient.begin();                        // Inicializa el cliente Modbus (master)
  modbusRTUClient.setServerAddress(PLC_SLAVE_ID); // Dirección del PLC (slave) a consultar
  Serial.println("Modbus master listo");
#endif

  Serial.println("Setup completado");
}

void loop() {
  // ⚠️ WATCHDOG: Alimentar al watchdog para evitar reinicio
  esp_task_wdt_reset();

  // Verificar conexión WiFi
  if (WiFi.status() != WL_CONNECTED) {
    Serial.println("WiFi desconectado, reconectando...");
    connectToWiFi();
  }

  // Sondear el estado de las válvulas con frecuencia (para no perder aperturas cortas).
  if (millis() - lastSondeoMs >= INTERVAL_SONDEO) {
    lastSondeoMs = millis();
    sondearValvulas();
  }

  delay(20);  // Pausa corta: mantiene el sondeo ágil sin saturar la CPU
}

// ========== FUNCIONES DE WIFI ==========
void connectToWiFi() {
  WiFi.mode(WIFI_STA);
  WiFi.begin(ssid, password);
  
  int intentos = 0;
  while (WiFi.status() != WL_CONNECTED && intentos < 20) {
    delay(500);
    esp_task_wdt_reset();  // Alimentar watchdog durante la espera de conexión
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

// ========== LECTURA DEL ESTADO DE VÁLVULAS ==========
// Lee el registro D del PLC con los bits de estado y lo devuelve en 'estado' (por referencia).
// Devuelve true si la lectura fue exitosa.
bool leerEstadoValvulas(uint16_t &estado) {
#if MODO_SIMULACION
  // --- Simulación: cada válvula cambia de estado al azar de vez en cuando ---
  // Mantiene el estado previo y, con baja probabilidad, conmuta alguna válvula.
  // Así se generan aperturas de duración variable para probar el cronometraje.
  static uint16_t estadoSim = 0;
  for (int i = 0; i < NUM_VALVULAS; i++) {
    if (random(0, 100) < 8) {                 // ~8% de probabilidad de conmutar por sondeo
      estadoSim ^= (1 << i);                  // invierte el bit i
    }
  }
  estado = estadoSim;
  return true;
#else
  // --- Lectura Modbus real de UN registro (los bits son las válvulas) ---
  uint16_t buf[1] = { 0 };
  int resultado = modbusRTUClient.readHoldingRegister(REG_ESTADO_VALVULAS, 1, buf);
  if (resultado == -1) {
    Serial.println("[MODBUS] Error: el PLC no respondió o rechazó la lectura");
    return false;
  }
  estado = buf[0];
  return true;
#endif
}

// ========== SONDEO + CRONOMETRAJE DE VÁLVULAS ==========
// Se llama cada INTERVAL_SONDEO ms. Detecta transiciones abierto/cerrado de cada
// válvula. Al CERRARSE una válvula, calcula la duración de la apertura, estima el
// volumen liberado y envía un evento al servidor.
void sondearValvulas() {
  uint16_t estado;
  if (!leerEstadoValvulas(estado)) {
    return;  // fallo de lectura: se reintenta en el siguiente sondeo
  }

  unsigned long ahora = millis();

  for (int i = 0; i < NUM_VALVULAS; i++) {
    bool abiertaAhora = (estado >> i) & 0x01;

    if (abiertaAhora && !valvulaAbierta[i]) {
      // --- Flanco de subida: la válvula ACABA DE ABRIR ---
      valvulaAbierta[i] = true;
      valvulaInicioMs[i] = ahora;
      Serial.print("[VALVULA] ABRE: ");
      Serial.println(valvulas[i].nombre);

    } else if (!abiertaAhora && valvulaAbierta[i]) {
      // --- Flanco de bajada: la válvula ACABA DE CERRAR ---
      valvulaAbierta[i] = false;
      unsigned long duracionMs = ahora - valvulaInicioMs[i];

      // Volumen ≈ caudal (L/min) × tiempo (min). duracionMs/60000 = minutos.
      float litros = valvulas[i].caudal_lpm * (duracionMs / 60000.0);

      Serial.print("[VALVULA] CIERRA: ");
      Serial.print(valvulas[i].nombre);
      Serial.print(" | abierta ");
      Serial.print(duracionMs);
      Serial.print(" ms | ~");
      Serial.print(litros, 2);
      Serial.println(" L");

      enviarEvento(i, duracionMs, litros);
    }
  }
}

// ========== ENVÍO DE EVENTO DE APERTURA A VERCEL ==========
// Reporta una apertura completa de una válvula: cuál, cuánto estuvo abierta y
// cuánto líquido se estima que liberó.
void enviarEvento(int indiceValvula, unsigned long duracionMs, float litros) {
  if (WiFi.status() != WL_CONNECTED) {
    Serial.println("WiFi no disponible, evento no enviado");
    return;
  }

  // Configurar cliente HTTPS
  client.setInsecure();  // Para desarrollo (sin verificación SSL)
  client.setTimeout(8);  // Timeout del socket TLS (segundos)

  HTTPClient https;
  https.setConnectTimeout(8000);  // 8 s para establecer la conexión
  https.setTimeout(8000);         // 8 s esperando respuesta del servidor

  if (!https.begin(client, serverURL)) {
    Serial.println("Error: No se pudo conectar al servidor");
    return;
  }

  https.addHeader("Content-Type", "application/json");

  // JSON del evento de apertura de válvula.
  StaticJsonDocument<256> doc;
  doc["sensor_id"]    = SENSOR_ID;
  doc["valvula"]      = valvulas[indiceValvula].nombre;
  doc["valvula_bit"]  = indiceValvula;
  doc["duracion_ms"]  = duracionMs;
  doc["litros"]       = round(litros * 100) / 100.0;  // 2 decimales
  doc["caudal_lpm"]   = valvulas[indiceValvula].caudal_lpm;

  String payload;
  serializeJson(doc, payload);

  Serial.print("Enviando evento: ");
  Serial.println(payload);

  int httpCode = https.POST(payload);
  if (httpCode > 0) {
    Serial.print("HTTP Response: ");
    Serial.println(httpCode);
    if (httpCode == HTTP_CODE_OK) {
      Serial.print("Respuesta: ");
      Serial.println(https.getString());
    }
  } else {
    Serial.print("Error HTTP: ");
    Serial.println(https.errorToString(httpCode));
  }

  https.end();
}
