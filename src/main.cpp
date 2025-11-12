#include <WiFi.h>
#include <WiFiUdp.h>
#include <HTTPClient.h>
#include <Update.h>

//firmware 1

// --- Configuration ---
const char* WIFI_SSID = "ACT Roadgrid 2.4GHz";
const char* WIFI_PASS = "Roadgrid1234";
const char* SERVER_IP = "192.168.0.4";  // PC running Python HTTP server
const uint16_t UDP_LISTEN_PORT = 4000;
const uint16_t UDP_BROADCAST_PORT = 5005;
const char* OTA_URL = "http://192.168.0.4:8000/firmware.bin";

// --- Globals ---
WiFiUDP udp;
unsigned long lastSend = 0;
unsigned long sendCount = 0;

// ---------- Wi-Fi ----------
void connectWiFi() {
  Serial.printf("Connecting to '%s' ...", WIFI_SSID);
  WiFi.mode(WIFI_STA);
  WiFi.begin(WIFI_SSID, WIFI_PASS);
  while (WiFi.status() != WL_CONNECTED) {
    delay(300);
    Serial.print(".");
  }
  Serial.printf("\n✅ Connected! IP: %s\n", WiFi.localIP().toString().c_str());
}

// ---------- Broadcast ----------
uint32_t ipToU32(const IPAddress &ip) {
  return ((uint32_t)ip[0] << 24) | ((uint32_t)ip[1] << 16) | ((uint32_t)ip[2] << 8) | ip[3];
}

IPAddress computeBroadcast() {
  IPAddress ip = WiFi.localIP(), nm = WiFi.subnetMask();
  uint32_t bc = (ipToU32(ip) & ipToU32(nm)) | (~ipToU32(nm));
  return IPAddress((bc >> 24) & 0xFF, (bc >> 16) & 0xFF, (bc >> 8) & 0xFF, bc & 0xFF);
}

void broadcastStatus() {
  String msg = "{";
  msg += "\"mac\":\"" + WiFi.macAddress() + "\",";
  msg += "\"ip\":\"" + WiFi.localIP().toString() + "\",";
  msg += "\"rssi\":" + String(WiFi.RSSI()) + ",";
  msg += "\"seq\":" + String(sendCount++);
  msg += "}";

  IPAddress bc = computeBroadcast();
  udp.beginPacket(bc, UDP_BROADCAST_PORT);
  udp.write((const uint8_t*)msg.c_str(), msg.length());
  udp.endPacket();
  Serial.printf("📡 Broadcast -> %s:%u : %s\n", bc.toString().c_str(), UDP_BROADCAST_PORT, msg.c_str());
}

// ---------- OTA Update ----------
bool performOTA(const char* url) {
  WiFiClient client;
  HTTPClient http;

  Serial.printf("Starting OTA from: %s\n", url);
  if (!http.begin(client, url)) {
    Serial.println("HTTP begin failed");
    return false;
  }

  int httpCode = http.GET();
  if (httpCode != 200) {
    Serial.printf("HTTP GET failed: %d\n", httpCode);
    http.end();
    return false;
  }

  int contentLength = http.getSize();
  if (contentLength <= 0) {
    Serial.println("Invalid content length");
    http.end();
    return false;
  }

  if (!Update.begin(contentLength)) {
    Serial.printf("Not enough space: %s\n", Update.errorString());
    http.end();
    return false;
  }

  WiFiClient *stream = http.getStreamPtr();
  size_t written = Update.writeStream(*stream);

  if (Update.end() && Update.isFinished()) {
    Serial.printf("✅ OTA success! %u bytes written.\n", (unsigned)written);
    Serial.println("Rebooting...");
    delay(1000);
    ESP.restart();
  } else {
    Serial.printf("OTA failed: %s\n", Update.errorString());
  }

  http.end();
  return true;
}

// ---------- UDP Command Handler ----------
void handleCommand(String cmd, IPAddress ip, uint16_t port) {
  cmd.trim();
  Serial.printf("Command from %s:%u -> %s\n", ip.toString().c_str(), port, cmd.c_str());

  if (cmd.equalsIgnoreCase("UPDATE")) {
    performOTA(OTA_URL);
  } else if (cmd.equalsIgnoreCase("STATUS")) {
    String reply = "WiFi OK | IP=" + WiFi.localIP().toString();
    udp.beginPacket(ip, port);
    udp.write((const uint8_t*)reply.c_str(), reply.length());
    udp.endPacket();
    Serial.println(reply);
  } else {
    String msg = "Unknown command";
    udp.beginPacket(ip, port);
    udp.write((const uint8_t*)msg.c_str(), msg.length());
    udp.endPacket();
  }
}

// ---------- Setup & Loop ----------
void setup() {
  Serial.begin(115200);
  delay(200);
  Serial.println("=== ESP32 OTA Firmware ABHISHEK ===");
  connectWiFi();
  udp.begin(UDP_LISTEN_PORT);
  Serial.printf("Listening for UDP commands on port %u\n", UDP_LISTEN_PORT);

}

void loop() {
  // Handle UDP messages
  int len = udp.parsePacket();
  if (len > 0) {
    char buf[256];
    int n = udp.read(buf, sizeof(buf) - 1);
    buf[n] = 0;
    handleCommand(String(buf), udp.remoteIP(), udp.remotePort());
  }

  // Broadcast every 3 seconds
  if (millis() - lastSend > 3000) {
    lastSend = millis();
    broadcastStatus();
  }
}
