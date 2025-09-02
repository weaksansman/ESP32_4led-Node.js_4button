#include <WiFi.h>
#include <WebServer.h>
#include <WebSocketsServer.h>
#include <ArduinoJson.h>

// IMPORTANT: Replace these with your actual Wi-Fi credentials
//little note ESP32 doesn't suppose 5GHz 
const char* ssid = "somkha";
const char* password = "somkha1234";

// LED pins - your specific pins
//note pls change it 
const int ledPins[] = {13, 12, 14, 27}; // GPIO pins for 4 LEDs
const int numLeds = 4;

// Servers
WebServer server(80);
WebSocketsServer webSocket = WebSocketsServer(4);  // WebSocket on port 4

// LED states tracking
bool ledStates[] = {false, false, false, false};

void setup() {
  Serial.begin(115200);
  
  // Initialize LED pins
  for (int i = 0; i < numLeds; i++) {
    pinMode(ledPins[i], OUTPUT);
    digitalWrite(ledPins[i], LOW);
    ledStates[i] = false;
  }
  
  // Connect to WiFi
  WiFi.begin(ssid, password);
  Serial.print("Connecting to WiFi");
  
  int attempts = 0;
  while (WiFi.status() != WL_CONNECTED && attempts < 30) {
    delay(500);
    Serial.print(".");
    attempts++;
  }
  
  if (WiFi.status() == WL_CONNECTED) {
    Serial.println();
    Serial.print("Connected! IP address: ");
    Serial.println(WiFi.localIP());
  } else {
    Serial.println();
    Serial.println("Failed to connect to WiFi. Please check your SSID and password.");
  }
  
  // Setup HTTP routes
  server.on("/", HTTP_GET, handleRoot);
  server.on("/led", HTTP_POST, handleLedControl);
  server.on("/status", HTTP_GET, handleStatus);
  
  // Enable CORS
  server.enableCORS(true);
  
  // Start servers only if connected to WiFi
  if (WiFi.status() == WL_CONNECTED) {
    server.begin();
    webSocket.begin();
    webSocket.onEvent(webSocketEvent);
    
    Serial.println("HTTP server started on port 80");
    Serial.println("WebSocket server started on port 4");
    Serial.println("LED Control Pins: 13, 12, 14, 27");
    
    // Send initial status
    broadcastStatus();
  }
}

void loop() {
  if (WiFi.status() == WL_CONNECTED) {
    server.handleClient();
    webSocket.loop();
  }
}

void webSocketEvent(uint8_t num, WStype_t type, uint8_t * payload, size_t length) {
  switch(type) {
    case WStype_DISCONNECTED:
      Serial.printf("[%u] Disconnected!\n", num);
      break;
      
    case WStype_CONNECTED: {
      IPAddress ip = webSocket.remoteIP(num);
      Serial.printf("[%u] Connected from %d.%d.%d.%d\n", num, ip[0], ip[1], ip[2], ip[3]);
      
      // Send current status to newly connected client
      sendStatusToClient(num);
      break;
    }
    
    case WStype_TEXT: {
      String message = String((char*)payload);
      Serial.printf("[%u] Received: %s\n", num, message.c_str());
      
      // Parse JSON command
      DynamicJsonDocument doc(200);
      DeserializationError error = deserializeJson(doc, message);
      
      if (!error) {
        String command = doc["command"];
        
        if (command == "toggle_led") {
          int ledIndex = doc["led"];
          if (ledIndex >= 0 && ledIndex < numLeds) {
            toggleLED(ledIndex);
          }
        } else if (command == "set_led") {
          int ledIndex = doc["led"];
          bool state = doc["state"];
          if (ledIndex >= 0 && ledIndex < numLeds) {
            setLED(ledIndex, state);
          }
        } else if (command == "get_status") {
          sendStatusToClient(num);
        }
      }
      break;
    }
    
    default:
      break;
  }
}
//unneeded beacause node.js run server.js with also run index.html yknow
void handleRoot() {
  String html = R"(
<!DOCTYPE html>
<html>
<head>
    <title>ESP32 LED Controller</title>
    <meta name="viewport" content="width=device-width, initial-scale=1">
    <style>
        body { font-family: Arial; text-align: center; margin: 20px; }
        .status { background: #f0f0f0; padding: 15px; margin: 10px 0; border-radius: 8px; }
    </style>
</head>
<body>
    <h1>🔆 ESP32 LED Controller</h1>
    <div class="status">
        <h3>WebSocket Communication Active</h3>
        <p>HTTP Server: Port 80</p>
        <p>WebSocket Server: Port 4</p>
        <p>LED Pins: 13, 12, 14, 27</p>
    </div>
    <p>Use the Node.js interface to control LEDs via WebSocket!</p>
</body>
</html>
  )";
  
  server.send(200, "text/html", html);
}

void handleLedControl() {
  if (server.hasArg("plain")) {
    String body = server.arg("plain");
    DynamicJsonDocument doc(200);
    
    DeserializationError error = deserializeJson(doc, body);
    
    if (!error) {
      int ledIndex = doc["led"];
      bool state = doc["state"];
      
      if (ledIndex >= 0 && ledIndex < numLeds) {
        setLED(ledIndex, state);
        
        String response = "{\"success\": true, \"led\": " + String(ledIndex) + 
                          ", \"state\": " + (state ? "true" : "false") + "}";
        server.send(200, "application/json", response);
      } else {
        server.send(400, "application/json", "{\"error\": \"Invalid LED index\"}");
      }
    } else {
      server.send(400, "application/json", "{\"error\": \"Invalid JSON\"}");
    }
  } else {
    server.send(400, "application/json", "{\"error\": \"No data received\"}");
  }
}

void handleStatus() {
  String json = "{\"leds\": [";
  for (int i = 0; i < numLeds; i++) {
    json += ledStates[i] ? "true" : "false";
    if (i < numLeds - 1) json += ",";
  }
  json += "], \"pins\": [13, 12, 14, 27]}";
  
  server.send(200, "application/json", json);
}

void setLED(int ledIndex, bool state) {
  digitalWrite(ledPins[ledIndex], state ? HIGH : LOW);
  ledStates[ledIndex] = state;
  
  Serial.println("LED" + String(ledIndex + 1) + " (Pin " + String(ledPins[ledIndex]) + 
                ") set to " + (state ? "HIGH" : "LOW"));
  
  broadcastStatus();
}

void toggleLED(int ledIndex) {
  setLED(ledIndex, !ledStates[ledIndex]);
}

void broadcastStatus() {
  String statusJson = createStatusJson();
  webSocket.broadcastTXT(statusJson);
}

void sendStatusToClient(uint8_t clientNum) {
  String statusJson = createStatusJson();
  webSocket.sendTXT(clientNum, statusJson);
}

String createStatusJson() {
  DynamicJsonDocument doc(300);
  doc["type"] = "status_update";
  
  JsonArray leds = doc.createNestedArray("leds");
  JsonArray pins = doc.createNestedArray("pins");
  JsonArray states = doc.createNestedArray("states");
  
  for (int i = 0; i < numLeds; i++) {
    leds.add(ledStates[i]);
    pins.add(ledPins[i]);
    states.add(ledStates[i] ? "HIGH" : "LOW");
  }
  
  String jsonString;
  serializeJson(doc, jsonString);
  return jsonString;
}
