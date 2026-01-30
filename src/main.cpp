/*********
  Wemos D1 Mini with DS18B20 and Zabbix
  DS18B20 connected to D3 (GPIO0)
*********/

#include <ESP8266WiFi.h>
#include <ESP8266mDNS.h>
#include <WiFiUdp.h>
#include <ArduinoOTA.h>
#include <OneWire.h>

// Настройки WiFi
const char* ssid = "_!_";
const char* password = "89221117532";

// Настройки DS18B20 - ВАЖНО: D3 на Wemos D1 Mini = GPIO0
#define ONE_WIRE_BUS D3  // GPIO0 для Wemos D1 Mini

// Серверы
const int LED_PIN = LED_BUILTIN; // LED на Wemos D1 Mini на GPIO2
WiFiServer server(80);
WiFiServer server2(10050); // Zabbix порт

// Инициализация OneWire
OneWire oneWire(ONE_WIRE_BUS);

// Переменные
float temperature = 0;
bool ds18b20_found = false;
byte ds18b20_addr[8];
unsigned long lastTempRead = 0;
const unsigned long TEMP_READ_INTERVAL = 5000;

void printWiFiStatus() {
  Serial.println("\n=== WiFi Status ===");
  Serial.printf("SSID: %s\n", WiFi.SSID().c_str());
  
  switch(WiFi.status()) {
    case WL_CONNECTED:
      Serial.println("Status: CONNECTED");
      Serial.printf("IP: %s\n", WiFi.localIP().toString().c_str());
      Serial.printf("RSSI: %d dBm\n", WiFi.RSSI());
      break;
    case WL_NO_SSID_AVAIL:
      Serial.println("Status: Network not found");
      break;
    case WL_CONNECT_FAILED:
      Serial.println("Status: Connection failed");
      break;
    default:
      Serial.printf("Status: %d\n", WiFi.status());
  }
  Serial.println("===================\n");
}

bool findDS18B20() {
  Serial.println("\n=== Searching for DS18B20 ===");
  Serial.printf("Pin: D3 (GPIO%d)\n", ONE_WIRE_BUS);
  Serial.println("Wemos D1 Mini detected");
  
  // Сбрасываем поиск
  oneWire.reset_search();
  delay(250);
  
  // Ищем датчик
  if (!oneWire.search(ds18b20_addr)) {
    Serial.println("No 1-Wire devices found!");
    return false;
  }
  
  // Проверяем CRC
  if (OneWire::crc8(ds18b20_addr, 7) != ds18b20_addr[7]) {
    Serial.println("CRC error!");
    return false;
  }
  
  // Выводим адрес
  Serial.print("Found device: ");
  for (int i = 0; i < 8; i++) {
    if (ds18b20_addr[i] < 16) Serial.print("0");
    Serial.print(ds18b20_addr[i], HEX);
    if (i < 7) Serial.print(":");
  }
  Serial.println();
  
  // Проверяем тип
  Serial.printf("Family code: 0x%02X\n", ds18b20_addr[0]);
  
  if (ds18b20_addr[0] == 0x28) {
    Serial.println("Device type: DS18B20");
  } else if (ds18b20_addr[0] == 0x10) {
    Serial.println("Device type: DS18S20");
  } else {
    Serial.printf("Unknown device type: 0x%02X\n", ds18b20_addr[0]);
    Serial.println("But will try to read anyway...");
  }
  
  return true;
}

bool initDS18B20() {
  Serial.println("\n=== Initializing DS18B20 on Wemos D1 Mini ===");
  
  for (int attempt = 1; attempt <= 5; attempt++) {
    Serial.printf("Attempt %d: ", attempt);
    
    if (findDS18B20()) {
      // Настраиваем разрешение
      oneWire.reset();
      oneWire.select(ds18b20_addr);
      oneWire.write(0x4E); // Write scratchpad
      oneWire.write(0);    // TL
      oneWire.write(0);    // TH
      oneWire.write(0x7F); // 12-bit resolution
      
      Serial.println("SUCCESS!");
      return true;
    }
    
    Serial.println("Failed");
    delay(1000);
  }
  
  Serial.println("\n=== DS18B20 NOT FOUND ===");
  Serial.println("Possible issues:");
  Serial.println("1. Check power: DS18B20 needs 3.3V (NOT 5V!)");
  Serial.println("2. Check wiring:");
  Serial.println("   - RED (VCC) -> 3.3V pin");
  Serial.println("   - BLACK (GND) -> GND pin");
  Serial.println("   - YELLOW (DQ) -> D3 pin");
  Serial.println("3. Add 4.7kΩ resistor between DQ and 3.3V");
  Serial.println("4. Try different DS18B20");
  
  return false;
}

float readDS18B20() {
  byte data[12];
  
  // Запускаем преобразование
  oneWire.reset();
  oneWire.select(ds18b20_addr);
  oneWire.write(0x44, 1); // Start conversion
  
  // Ждем завершения
  delay(750);
  
  // Читаем данные
  oneWire.reset();
  oneWire.select(ds18b20_addr);
  oneWire.write(0xBE); // Read scratchpad
  
  // Читаем 9 байт
  for (int i = 0; i < 9; i++) {
    data[i] = oneWire.read();
  }
  
  // Проверяем CRC
  if (OneWire::crc8(data, 8) != data[8]) {
    Serial.println("DS18B20 CRC error!");
    return -999.9;
  }
  
  // Конвертируем в температуру
  int16_t raw = (data[1] << 8) | data[0];
  return (float)raw / 16.0;
}

void updateTemperature() {
  if (millis() - lastTempRead >= TEMP_READ_INTERVAL) {
    lastTempRead = millis();
    
    if (ds18b20_found) {
      float newTemp = readDS18B20();
      
      if (newTemp > -100) {
        temperature = newTemp;
        Serial.printf("Temperature updated: %.2f°C\n", temperature);
      } else {
        Serial.println("Error reading temperature!");
      }
    }
  }
}

void setup() {
  Serial.begin(115200);
  delay(2000);
  
  Serial.println("\n\n========================================");
  Serial.println("Wemos D1 Mini with DS18B20");
  Serial.println("Board: Wemos D1 Mini");
  Serial.println("DS18B20 pin: D3 (GPIO0)");
  Serial.println("========================================");
  
  // Инициализация LED (на Wemos LED на GPIO2)
  pinMode(LED_PIN, OUTPUT);
  digitalWrite(LED_PIN, HIGH); // LED OFF (активный LOW)
  
  // Быстрое мигание
  for(int i = 0; i < 3; i++) {
    digitalWrite(LED_PIN, LOW);
    delay(100);
    digitalWrite(LED_PIN, HIGH);
    delay(100);
  }
  
  // Инициализация DS18B20
  ds18b20_found = initDS18B20();
  
  if (ds18b20_found) {
    // Первое чтение
    temperature = readDS18B20();
    Serial.printf("Initial temperature: %.2f°C\n", temperature);
  } else {
    temperature = 25.0; // Заглушка
    Serial.println("Using dummy temperature data");
  }
  
  // Подключение к WiFi
  Serial.println("\n=== Connecting to WiFi ===");
  Serial.printf("SSID: %s\n", ssid);
  
  WiFi.mode(WIFI_STA);
  WiFi.persistent(false);
  WiFi.setAutoReconnect(true);
  WiFi.begin(ssid, password);
  
  int attempts = 0;
  while (WiFi.status() != WL_CONNECTED && attempts < 30) {
    digitalWrite(LED_PIN, !digitalRead(LED_PIN));
    Serial.print(".");
    delay(500);
    attempts++;
  }
  
  Serial.println();
  
  if (WiFi.status() == WL_CONNECTED) {
    digitalWrite(LED_PIN, LOW); // LED ON
    Serial.println("\n✓ WiFi CONNECTED!");
    printWiFiStatus();
    
    // Настройка OTA
    ArduinoOTA.onStart([]() {
      Serial.println("OTA Update Start");
    });
    ArduinoOTA.onEnd([]() {
      Serial.println("\nOTA Update End");
    });
    ArduinoOTA.onProgress([](unsigned int progress, unsigned int total) {
      Serial.printf("OTA Progress: %u%%\r", (progress / (total / 100)));
    });
    ArduinoOTA.onError([](ota_error_t error) {
      Serial.printf("OTA Error[%u]: ", error);
      if (error == OTA_AUTH_ERROR) Serial.println("Auth Failed");
      else if (error == OTA_BEGIN_ERROR) Serial.println("Begin Failed");
      else if (error == OTA_CONNECT_ERROR) Serial.println("Connect Failed");
      else if (error == OTA_RECEIVE_ERROR) Serial.println("Receive Failed");
      else if (error == OTA_END_ERROR) Serial.println("End Failed");
    });
    
    ArduinoOTA.begin();
    Serial.println("OTA Ready");
    
    // Запуск серверов
    server.begin();
    server2.begin();
    Serial.printf("Web server: http://%s\n", WiFi.localIP().toString().c_str());
    Serial.printf("Zabbix server: port 10050\n");
    Serial.println("Zabbix keys: agent.ping, env.temp");
    
  } else {
    Serial.println("\n✗ WiFi CONNECTION FAILED!");
  }
  
  Serial.println("\n=== System Ready ===");
  Serial.printf("Board: Wemos D1 Mini\n");
  Serial.printf("Chip ID: 0x%08X\n", ESP.getChipId());
  Serial.printf("Free Heap: %d bytes\n", ESP.getFreeHeap());
  Serial.println("========================================\n");
}

void loop() {
  // OTA
  ArduinoOTA.handle();
  
  // Температура
  updateTemperature();
  
  // Периодический статус
  static unsigned long lastStatus = 0;
  if (millis() - lastStatus >= 10000) {
    lastStatus = millis();
    
    Serial.printf("[%lu sec] ", millis()/1000);
    Serial.printf("WiFi: %d dBm | ", WiFi.RSSI());
    Serial.printf("Heap: %d bytes", ESP.getFreeHeap());
    
    if (ds18b20_found) {
      Serial.printf(" | Temp: %.2f°C", temperature);
    } else {
      Serial.print(" | DS18B20: NOT FOUND");
    }
    Serial.println();
  }
  
  // Zabbix сервер
  WiFiClient zabbixClient = server2.accept();
  if (zabbixClient) {
    Serial.println("Zabbix client connected");
    
    String request = zabbixClient.readStringUntil('\n');
    request.trim();
    Serial.printf("Zabbix key: '%s'\n", request.c_str());
    
    String response = "";
    
    if (request == "agent.ping") {
      response = "1";
      Serial.println("-> Returning: 1");
    }
    else if (request == "env.temp") {
      if (ds18b20_found) {
        response = String(temperature, 2);
        Serial.printf("-> Returning: %.2f°C\n", temperature);
      } else {
        response = String(temperature, 1); // Заглушка
        Serial.printf("-> Returning dummy: %.1f°C\n", temperature);
      }
    }
    else {
      response = "ZBX_NOTSUPPORTED";
      Serial.println("-> Returning: ZBX_NOTSUPPORTED");
    }
    
    // Zabbix протокол
    zabbixClient.print("ZBXD\x01");
    uint32_t resp_len = response.length();
    zabbixClient.write((uint8_t*)&resp_len, 4);
    zabbixClient.write("\x00\x00\x00\x00", 4);
    zabbixClient.print(response);
    
    delay(10);
    zabbixClient.stop();
    Serial.println("Zabbix client disconnected");
  }
  
  // Веб-сервер
  WiFiClient webClient = server.accept();
  if (webClient) {
    Serial.println("Web client connected");
    
    String request = webClient.readStringUntil('\r');
    Serial.println("HTTP: " + request);
    
    // LED управление
    if (request.indexOf("GET /LED=ON") != -1) {
      digitalWrite(LED_PIN, LOW);
      Serial.println("LED turned ON");
    } 
    else if (request.indexOf("GET /LED=OFF") != -1) {
      digitalWrite(LED_PIN, HIGH);
      Serial.println("LED turned OFF");
    }
    
    // HTML ответ
    webClient.println("HTTP/1.1 200 OK");
    webClient.println("Content-Type: text/html; charset=UTF-8");
    webClient.println("Connection: close");
    webClient.println();
    webClient.println("<!DOCTYPE HTML>");
    webClient.println("<html><head>");
    webClient.println("<meta name=\"viewport\" content=\"width=device-width, initial-scale=1\">");
    webClient.println("<title>Wemos D1 Mini Monitor</title>");
    webClient.println("<style>");
    webClient.println("body { font-family: Arial; margin: 20px; background: #f8f9fa; }");
    webClient.println(".container { max-width: 600px; margin: auto; background: white; padding: 25px; border-radius: 15px; box-shadow: 0 4px 15px rgba(0,0,0,0.1); }");
    webClient.println("h1 { color: #2c3e50; text-align: center; margin-bottom: 25px; }");
    webClient.println(".card { background: linear-gradient(135deg, #667eea 0%, #764ba2 100%); color: white; padding: 20px; border-radius: 10px; margin: 15px 0; }");
    webClient.println(".temp { font-size: 36px; font-weight: bold; text-align: center; margin: 10px 0; }");
    webClient.println(".btn { padding: 12px 24px; margin: 8px; border: none; border-radius: 8px; cursor: pointer; color: white; font-weight: bold; text-decoration: none; display: inline-block; }");
    webClient.println(".btn-on { background: #00b09b; }");
    webClient.println(".btn-off { background: #ff416c; }");
    webClient.println(".status { padding: 8px 15px; border-radius: 20px; display: inline-block; font-size: 14px; }");
    webClient.println(".status-ok { background: #28a745; }");
    webClient.println(".status-error { background: #dc3545; }");
    webClient.println("</style>");
    webClient.println("</head><body>");
    webClient.println("<div class=\"container\">");
    webClient.println("<h1>🚀 Wemos D1 Mini Monitor</h1>");
    
    // Карточка температуры
    webClient.println("<div class=\"card\">");
    webClient.println("<h2>🌡️ Temperature Sensor</h2>");
    if (ds18b20_found) {
      webClient.println("<span class=\"status status-ok\">✅ CONNECTED</span>");
      webClient.printf("<div class=\"temp\">%.2f °C</div>", temperature);
      webClient.println("<p>Sensor: DS18B20 on pin D3</p>");
    } else {
      webClient.println("<span class=\"status status-error\">❌ NOT FOUND</span>");
      webClient.printf("<div class=\"temp\">%.1f °C</div>", temperature);
      webClient.println("<p><em>Using dummy data</em></p>");
      webClient.println("<p>Check DS18B20 wiring:</p>");
      webClient.println("<ul>");
      webClient.println("<li>VCC → 3.3V pin</li>");
      webClient.println("<li>GND → GND pin</li>");
      webClient.println("<li>DATA → D3 pin</li>");
      webClient.println("<li>Add 4.7kΩ resistor between DATA and 3.3V</li>");
      webClient.println("</ul>");
    }
    webClient.println("</div>");
    
    // Карточка управления
    webClient.println("<div class=\"card\">");
    webClient.println("<h2>💡 LED Control</h2>");
    webClient.printf("<p>Status: <strong>%s</strong></p>", 
                     digitalRead(LED_PIN) == LOW ? "ON 🔵" : "OFF ⚫");
    webClient.println("<br>");
    webClient.println("<a class=\"btn btn-on\" href=\"/LED=ON\">🔆 Turn ON</a>");
    webClient.println("<a class=\"btn btn-off\" href=\"/LED=OFF\">⚫ Turn OFF</a>");
    webClient.println("</div>");
    
    // Карточка WiFi
    webClient.println("<div class=\"card\">");
    webClient.println("<h2>📶 Network</h2>");
    webClient.printf("<p><strong>Board:</strong> Wemos D1 Mini</p>");
    webClient.printf("<p><strong>IP:</strong> %s</p>", WiFi.localIP().toString().c_str());
    webClient.printf("<p><strong>Signal:</strong> %d dBm</p>", WiFi.RSSI());
    webClient.printf("<p><strong>Zabbix:</strong> port 10050</p>");
    webClient.println("</div>");
    
    // Карточка системы
    webClient.println("<div class=\"card\">");
    webClient.println("<h2>📊 System</h2>");
    webClient.printf("<p><strong>Uptime:</strong> %lu seconds</p>", millis()/1000);
    webClient.printf("<p><strong>Free Memory:</strong> %d bytes</p>", ESP.getFreeHeap());
    webClient.printf("<p><strong>Chip ID:</strong> 0x%08X</p>", ESP.getChipId());
    webClient.println("</div>");
    
    webClient.println("</div>");
    webClient.println("</body></html>");
    
    delay(10);
    webClient.stop();
    Serial.println("Web client disconnected");
  }
  
  // Мигание LED
  static unsigned long lastBlink = 0;
  if (millis() - lastBlink >= 2000) {
    lastBlink = millis();
    digitalWrite(LED_PIN, !digitalRead(LED_PIN));
  }
  
  delay(10);
}