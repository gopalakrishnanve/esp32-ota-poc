// ESP32 OTA proof of concept: prints memory usage and updates itself
// from the latest GitHub release of your repository.
#include <WiFi.h>
#include <NetworkClientSecure.h>
#include <HTTPClient.h>
#include <HTTPUpdate.h>
#include <Preferences.h>

// ---- Edit this one line ----
#define GITHUB_REPO "gopalakrishnanve/esp32-ota-poc"
// ----------------------------

#ifndef FW_BUILD
#define FW_BUILD 0   // GitHub Actions sets this; 0 means flashed by USB
#endif

const char* RELEASE_URL =
    "https://github.com/" GITHUB_REPO "/releases/latest/download/";
    

const unsigned long REPORT_EVERY_MS = 5000;
const unsigned long CHECK_EVERY_MS  = 60000;

unsigned long lastReport = 0;
unsigned long lastCheck  = 0;

#define STATUS_URL "https://ntfy.sh/esp32-poc-CHANGE-THIS-83kq7x"
const unsigned long STATUS_EVERY_MS = 600000;   // 10 minutes
unsigned long lastStatus = 0;

void sendStatus() {
  NetworkClientSecure client;
  client.useBuiltinCACertBundle();
  HTTPClient http;
  if (!http.begin(client, STATUS_URL)) return;

   String msg = "OTA success, build " + String(FW_BUILD) +
               ", free heap " + String(ESP.getFreeHeap()) +
               ", lowest " + String(ESP.getMinFreeHeap()) +
               ", uptime " + String(millis() / 60000) + " min";
  int code = http.POST(msg);
  if (code != HTTP_CODE_OK) Serial.printf("Status failed, HTTP %d\n", code);
  http.end();
}


String askSerial(const char* prompt) {
  Serial.println(prompt);
  String value;
  while (value.length() == 0) {
    value = Serial.readStringUntil('\n');
    value.trim();
  }
  return value;
}

// Wi-Fi details are stored on the board, never in the code, so they
// don't end up in your repository or in the published firmware.
void connectWiFi() {
  Preferences prefs;
  prefs.begin("wifi", false);

  Serial.println("Send any text within 5 s to change Wi-Fi settings");
  unsigned long start = millis();
  while (millis() - start < 5000 && !Serial.available()) delay(50);
  if (Serial.available()) {
    Serial.readStringUntil('\n');
    prefs.clear();
  }

  if (!prefs.isKey("pass")) {
    prefs.putString("ssid", askSerial("Enter Wi-Fi name:"));
    prefs.putString("pass", askSerial("Enter Wi-Fi password:"));
  }

  WiFi.mode(WIFI_STA);
  WiFi.begin(prefs.getString("ssid").c_str(), prefs.getString("pass").c_str());
  prefs.end();

  Serial.print("Connecting to Wi-Fi");
  start = millis();
  while (WiFi.status() != WL_CONNECTED) {
    if (millis() - start > 30000) {
      Serial.println("\nWi-Fi failed, restarting");
      ESP.restart();
    }
    delay(500);
    Serial.print(".");
  }
  Serial.println(" connected");
}

void printMemory() {
  uint32_t total = ESP.getHeapSize();
  uint32_t freeHeap = ESP.getFreeHeap();
  Serial.printf("[build %d] OTA work %u / %u bytes, free %u, lowest %u, "
                "largest block %u\n",
                FW_BUILD, total - freeHeap, total, freeHeap,
                ESP.getMinFreeHeap(), ESP.getMaxAllocHeap());
}

// Returns the newest released build number, or -1 if it can't be read.
int latestBuild() {
  NetworkClientSecure client;
  client.useBuiltinCACertBundle();   // verify that we're talking to GitHub
  HTTPClient http;
  http.setFollowRedirects(HTTPC_STRICT_FOLLOW_REDIRECTS);

  if (!http.begin(client, String(RELEASE_URL) + "version.txt")) return -1;
  int code = http.GET();
  int build = -1;
  if (code == HTTP_CODE_OK) {
    build = http.getString().toInt();
  } else {
    Serial.printf("Version check failed, HTTP %d\n", code);
  }
  http.end();
  return build;
}

void checkForUpdate() {
  int latest = latestBuild();
  if (latest <= FW_BUILD) return;

  Serial.printf("Updating from build %d to %d\n", FW_BUILD, latest);
  NetworkClientSecure client;
  client.useBuiltinCACertBundle();
  httpUpdate.setFollowRedirects(HTTPC_STRICT_FOLLOW_REDIRECTS);

  // Reboots by itself if the update succeeds.
  if (httpUpdate.update(client, String(RELEASE_URL) + "firmware.bin") ==
      HTTP_UPDATE_FAILED) {
    Serial.printf("Update failed: %s\n",
                  httpUpdate.getLastErrorString().c_str());
  }
}



void setup() {
  Serial.begin(115200);
  delay(500);
  connectWiFi();
  checkForUpdate();
  lastCheck = millis();
  sendStatus();
  lastStatus = millis();
}

void loop() {
  if (millis() - lastReport >= REPORT_EVERY_MS) {
    lastReport = millis();
    printMemory();
  }

  if (millis() - lastCheck >= CHECK_EVERY_MS) {
    lastCheck = millis();
    if (WiFi.status() == WL_CONNECTED) checkForUpdate();
  }

    if (millis() - lastStatus >= STATUS_EVERY_MS) {
    lastStatus = millis();
    if (WiFi.status() == WL_CONNECTED) sendStatus();
  }
}
