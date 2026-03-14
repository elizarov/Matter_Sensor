#include <Matter.h>
#include <WiFi.h>
#include "secrets.h"

MatterOccupancySensor occupancySensor;

// ----- Hardware pins -----
#ifndef BOOT_PIN
  #define BOOT_PIN 0   // common on many ESP32 dev boards
#endif

// Status LED
const uint8_t ledPin = 2;

const uint8_t decommissionBtnPin = BOOT_PIN;

// Your sensor input pin:
const uint8_t sensePin = 4;

// sensePin behavior:
// - wired to GND when presence detected
// - INPUT_PULLUP => idle HIGH, active LOW
const bool activeLow = true;

// ----- Debounce -----
const uint32_t debounceMs = 30;
bool lastRawState = false;
bool stableState  = false;
uint32_t lastFlipMs = 0;

// Boot button handling (long press to decommission)
uint32_t bootBtnTs = 0;
bool bootBtnDown = false;
const uint32_t bootDebounceMs = 250;
const uint32_t decommissionHoldMs = 5000;

static bool readSensorRaw() {
  int lvl = digitalRead(sensePin);
  return activeLow ? (lvl == LOW) : (lvl == HIGH); // true = presence detected
}

static void setOccupancyAndLed(bool occupied) {
  occupancySensor.setOccupancy(occupied);
  digitalWrite(ledPin, occupied ? HIGH : LOW);
}

static volatile bool gotIPv4 = false;

static void onWiFi(WiFiEvent_t event, WiFiEventInfo_t info) {
  switch (event) {
    case ARDUINO_EVENT_WIFI_STA_CONNECTED:
      Serial.println("STA CONNECTED to AP");
      break;
    case ARDUINO_EVENT_WIFI_STA_DISCONNECTED:
      Serial.printf("DISCONNECTED reason=%d\n", (int)info.wifi_sta_disconnected.reason);
      break;
    case ARDUINO_EVENT_WIFI_STA_GOT_IP:
      gotIPv4 = true;
      Serial.print("IPv4: ");
      Serial.println(WiFi.localIP());
      break;
  }
}

void blinkLedDelay(int time) {
  digitalWrite(ledPin, 1);
  delay(time);
  digitalWrite(ledPin, 0);
}

void connectWiFi(const char* ssid, const char* pass) {
  WiFi.onEvent(onWiFi);
  WiFi.disconnect(true, true);   // clear old state
  delay(200);
  WiFi.mode(WIFI_STA);
  WiFi.setSleep(false);              // helps with beacon timeouts on some APs

  while (true) {
    blinkLedDelay(200);
    Serial.println("Scanning...");
    int n_networks = WiFi.scanNetworks();
    for (int i = 0; i < n_networks; i++) {
      Serial.printf("%2d: %s (RSSI %d)\n", i, WiFi.SSID(i).c_str(), WiFi.RSSI(i));
    }
    if (n_networks > 0) break;
    delay(1000);
  }

  gotIPv4 = false;
  Serial.println("Connecting...");
  WiFi.begin(ssid, pass);

  int n_wait = 0;
  while (!gotIPv4) {
    delay(200);
    blinkLedDelay(50);
    Serial.print(".");
    if (++n_wait % 100 == 0) Serial.println();
  }
  Serial.println();

  Serial.printf("isConnected=%d, IPv4=%s, RSSI=%d\n",
                WiFi.isConnected(),
                WiFi.localIP().toString().c_str(),
                WiFi.RSSI());

  blinkLedDelay(500);
}

void connectMatter() {
  Matter.begin();
  if (!Matter.isDeviceCommissioned()) {
    Serial.println("\nMatter Node is not commissioned yet.");
    Serial.println("Use your smart home app to add a Matter device.");
    Serial.printf("Manual pairing code: %s\r\n", Matter.getManualPairingCode().c_str());
    Serial.printf("QR code URL: %s\r\n", Matter.getOnboardingQRCodeUrl().c_str());

    while (!Matter.isDeviceCommissioned()) {
      delay(500);
      blinkLedDelay(500);
    }
    Serial.println("Commissioned. Ready.");
  }
}

void setup() {
  Serial.begin(115200);

  pinMode(ledPin, OUTPUT);
  digitalWrite(ledPin, LOW);

  pinMode(decommissionBtnPin, INPUT_PULLUP);

  if (activeLow) pinMode(sensePin, INPUT_PULLUP);
  else           pinMode(sensePin, INPUT_PULLDOWN);

  Serial.printf("Connecting to %s ...\r\n", ssid);
  connectWiFi(ssid, password);
  Serial.printf("Final status=%d\n", (int)WiFi.status());

  occupancySensor.begin(false);

  // Start Matter AFTER endpoints are initialized
  connectMatter();

  setOccupancyAndLed(false);
}

void loop() {
  // ---- Decommission button (BOOT) ----
  if (digitalRead(decommissionBtnPin) == LOW && !bootBtnDown) {
    bootBtnTs = millis();
    bootBtnDown = true;
  }
  uint32_t bootHeld = millis() - bootBtnTs;

  if (bootBtnDown && bootHeld > bootDebounceMs && digitalRead(decommissionBtnPin) == HIGH) {
    bootBtnDown = false; // released
  }

  if (bootBtnDown && bootHeld > decommissionHoldMs) {
    Serial.println("Decommissioning (factory reset)...");
    Matter.decommission();
    bootBtnTs = millis(); // prevent re-trigger while reboot/reset happens
  }

  // ---- Sense pin -> Occupancy Sensor (debounced) ----
  bool raw = readSensorRaw();
  if (raw != lastRawState) {
    lastRawState = raw;
    lastFlipMs = millis();
  }

  if ((millis() - lastFlipMs) >= debounceMs && raw != stableState) {
    stableState = raw;
    setOccupancyAndLed(stableState);
    Serial.printf("Occupancy: %s\r\n", stableState ? "DETECTED" : "CLEAR");
  }

  delay(10);
}
