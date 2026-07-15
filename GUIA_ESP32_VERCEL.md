# 🚀 Configuración ESP32 → Vercel

## 📋 Requisitos
- ESP32 conectado por USB a tu PC
- Arduino IDE con soporte para ESP32 instalado
- Librerías:
  - `WiFi` (incluida)
  - `HTTPClient` (incluida)
  - `ArduinoJson` (instalar desde Arduino IDE)

## 📦 Instalar ArduinoJson
1. Arduino IDE → Sketch → Include Library → Manage Libraries
2. Buscar: `ArduinoJson`
3. Instalar versión 7.0.0 o superior

## ⚙️ Configuración del Código

### 1. WiFi (IMPORTANTE)
```cpp
const char* ssid = "TU_SSID";              // Tu nombre de WiFi
const char* password = "TU_PASSWORD";      // Tu contraseña
```

### 2. Sensor
```cpp
const int SENSOR_PIN = 34;                 // Pin donde conectas sensor (GPIO 34 analógico)
const int SENSOR_ID = 1;                   // ID del sensor
const unsigned long INTERVAL_LECTURAS = 10000;  // Cada 10 segundos
```

### 3. Sin Hardware (Testing)
Descomenta la línea en `leerSensor()`:
```cpp
// int valor = random(0, 4095);  // Genera valores aleatorios
```

## 🔧 Cómo usar

### Opción A: Con Hardware Real
1. Conecta tu sensor al GPIO 34 del ESP32
2. Configura SSID y PASSWORD
3. Carga el código
4. Abre Serial Monitor (115200 baud)
5. Verifica que envía datos

### Opción B: Sin Hardware (Prueba)
1. Descomenta la línea `int valor = random(0, 4095);`
2. Comenta `int valor = analogRead(SENSOR_PIN);`
3. Sigue pasos 2-5 de arriba

## ✅ Verificación

En Serial Monitor deberías ver:
```
=== ESP32 Iniciando ===
Conectando a WiFi...
.....
WiFi conectado!
IP: 192.168.1.100

Enviando: {"sensor_id":1,"valor":2048}
HTTP Response: 200
Respuesta: {"ok":true}
```

## 🔍 Debugging

**No se conecta a WiFi:**
- Verifica SSID y contraseña
- Comprueba que el ESP32 tiene antena conectada
- Reinicia el ESP32

**Error HTTP 404:**
- Verifica URL: `https://prueba-esp32.vercel.app/api/lecturas`
- Verifica que Vercel está deployado

**Error de certificado SSL:**
- Ya está configurado con `client->setInsecure()` para desarrollo
- Para producción, agregar certificado

## 📊 Ver datos en Vercel

Accede a: `https://prueba-esp32.vercel.app/api/lecturas`

Deberías ver un JSON con las últimas 50 lecturas.

## 🔄 Próximos pasos: Modbus ESP-PLC

Cuando tengas el hardware PLC, reemplazarás `leerSensor()` con:
```cpp
int leerSensor() {
  // Lectura del PLC vía Modbus
  return registroPLC;
}
```
