#include <ESPmDNS.h>
#include <Arduino.h>
#include "esp_camera.h"
#include <WiFi.h>
#include <esp_task_wdt.h>

// ===========================
// Select camera model in board_config.h
// ===========================
#include "board_config.h"

// ===========================
// Mannequin project change: read Wi-Fi credentials from a local header
// ===========================
#include "secrets.h"

// mannequin dns configuration
const char *hostname = "mannequin-cam";

void startCameraServer();
void setupLedFlash();

// ============================================================
// WATCHDOG CONFIGURATION
// ============================================================

const uint32_t WATCHDOG_TIMEOUT_MS = 30000;

bool watchdogReady = false;

void initializeWatchdog() {
  esp_task_wdt_config_t config = {};

  config.timeout_ms = WATCHDOG_TIMEOUT_MS;
  config.idle_core_mask = (1U << portNUM_PROCESSORS) - 1U;
  config.trigger_panic = true;


  esp_err_t result = esp_task_wdt_init(&config);

  // Reconfigure if the watchdog is already initialized
  if (result == ESP_ERR_INVALID_STATE) {
    result = esp_task_wdt_reconfigure(&config);
  }

  if (result != ESP_OK) {
    Serial.printf("[WDT] Initialization failed: %d\n", result);
    return;
  }

  // Subscribe the current Arduino task if not subscribed
  if (esp_task_wdt_status(NULL) != ESP_OK) {
    result = esp_task_wdt_add(NULL);

    if (result != ESP_OK) {
      Serial.printf("[WDT] Subscription failed: %d\n", result);
      return;
    }
  }

  watchdogReady = true;

  Serial.println("[WDT] Watchdog initialized (30 seconds)");
}

// ============================================================
// WIFI CONNECTION MANAGEMENT
// ============================================================

const unsigned long WIFI_RETRY_INTERVAL = 15000;
const unsigned long WIFI_RESTART_TIMEOUT = 300000;
const uint8_t WIFI_MAX_RETRIES = 3;
const unsigned long MDNS_RETRY_INTERVAL = 30000;

unsigned long lastMDNSAttempt = 0;
unsigned long lastWiFiAttempt = 0;
unsigned long disconnectedSince = 0;

uint8_t wifiRetryCount = 0;

bool wifiWasConnected = false;
bool cameraServerStarted = false;
bool mdnsStarted = false;

void initializeWiFi() {
  WiFi.persistent(false);
  WiFi.mode(WIFI_STA);
  WiFi.setAutoReconnect(true);
  WiFi.setSleep(false);

  Serial.printf("[WiFi] Connecting to %s\n", ssid);

  WiFi.begin(ssid, password);

  lastWiFiAttempt = millis();
}

void manageWiFi() {
  unsigned long currentMillis = millis();

  // WiFi connected and IP address obtained
  if (WiFi.status() == WL_CONNECTED && WiFi.localIP() != IPAddress(0, 0, 0, 0)) {

    if (!wifiWasConnected) {
      wifiWasConnected = true;
      wifiRetryCount = 0;

      Serial.println("[WiFi] Connected");
      Serial.print("[WiFi] IP Address: ");
      Serial.println(WiFi.localIP());

      Serial.print("[WiFi] RSSI: ");
      Serial.println(WiFi.RSSI());

      // Reinitialize mDNS after every reconnection
      if (mdnsStarted) {
        MDNS.end();
      }

      lastMDNSAttempt = millis();
      mdnsStarted = MDNS.begin(hostname);

      if (mdnsStarted) {
        MDNS.addService("http", "tcp", 80);
        Serial.printf("[mDNS] %s.local\n", hostname);
      }

      // Only start the camera server once
      if (!cameraServerStarted) {
        startCameraServer();
        cameraServerStarted = true;
      }

      Serial.print("[Camera] Ready: http://");
      Serial.println(WiFi.localIP());

      if (mdnsStarted) {
        Serial.printf("[Camera] Hostname: http://%s.local\n", hostname);
      }
    }

    return;
  }

  // Detect when an existing connection is lost
  if (wifiWasConnected) {
    wifiWasConnected = false;
    disconnectedSince = currentMillis;
    lastWiFiAttempt = currentMillis;

    Serial.println("[WiFi] Connection lost");

    if (mdnsStarted) {
      MDNS.end();
      mdnsStarted = false;
    }
  }

  // Last resort: restart after 5 minutes without WiFi
  if (currentMillis - disconnectedSince >= WIFI_RESTART_TIMEOUT) {

    Serial.println("[WiFi] Recovery timeout. Restarting ESP32...");
    delay(100);
    ESP.restart();
  }

  // Give each connection attempt sufficient time
  if (currentMillis - lastWiFiAttempt < WIFI_RETRY_INTERVAL) {
    return;
  }

  lastWiFiAttempt = currentMillis;
  wifiRetryCount++;

  Serial.printf(
    "[WiFi] Reconnection attempt %u | Status: %d\n",
    wifiRetryCount,
    WiFi.status());

  // Reset the WiFi interface after repeated failures
  if (wifiRetryCount >= WIFI_MAX_RETRIES) {
    Serial.println("[WiFi] Resetting WiFi interface");

    WiFi.disconnect(true, false);
    WiFi.mode(WIFI_OFF);

    delay(200);

    initializeWiFi();

    wifiRetryCount = 0;
  } else {
    WiFi.reconnect();
  }
}

void manageMDNS() {
  if (WiFi.status() != WL_CONNECTED || WiFi.localIP() == IPAddress(0, 0, 0, 0)) {
    return;
  }

  if (mdnsStarted) {
    return;
  }

  unsigned long currentMillis = millis();

  if (currentMillis - lastMDNSAttempt < MDNS_RETRY_INTERVAL) {
    return;
  }

  lastMDNSAttempt = currentMillis;

  Serial.println("[mDNS] Attempting recovery");

  mdnsStarted = MDNS.begin(hostname);

  if (mdnsStarted) {
    MDNS.addService("http", "tcp", 80);
    Serial.printf("[mDNS] Recovery successful: %s.local\n", hostname);
  } else {
    Serial.println("[mDNS] Recovery failed");
  }
}

  void setup() {
    Serial.begin(115200);
    Serial.setDebugOutput(true);
    Serial.println();

    // Initialize watchdog
    initializeWatchdog();

    camera_config_t config = {};
    config.ledc_channel = LEDC_CHANNEL_0;
    config.ledc_timer = LEDC_TIMER_0;
    config.pin_d0 = Y2_GPIO_NUM;
    config.pin_d1 = Y3_GPIO_NUM;
    config.pin_d2 = Y4_GPIO_NUM;
    config.pin_d3 = Y5_GPIO_NUM;
    config.pin_d4 = Y6_GPIO_NUM;
    config.pin_d5 = Y7_GPIO_NUM;
    config.pin_d6 = Y8_GPIO_NUM;
    config.pin_d7 = Y9_GPIO_NUM;
    config.pin_xclk = XCLK_GPIO_NUM;
    config.pin_pclk = PCLK_GPIO_NUM;
    config.pin_vsync = VSYNC_GPIO_NUM;
    config.pin_href = HREF_GPIO_NUM;
    config.pin_sccb_sda = SIOD_GPIO_NUM;
    config.pin_sccb_scl = SIOC_GPIO_NUM;
    config.pin_pwdn = PWDN_GPIO_NUM;
    config.pin_reset = RESET_GPIO_NUM;
    config.xclk_freq_hz = 20000000;
    config.frame_size = FRAMESIZE_UXGA;
    config.pixel_format = PIXFORMAT_JPEG;  // for streaming
    //config.pixel_format = PIXFORMAT_RGB565; // for face detection/recognition
    config.grab_mode = CAMERA_GRAB_WHEN_EMPTY;
    config.fb_location = CAMERA_FB_IN_PSRAM;
    config.jpeg_quality = 25;
    config.fb_count = 1;

    // if PSRAM IC present, init with UXGA resolution and higher JPEG quality
    //                      for larger pre-allocated frame buffer.
    if (config.pixel_format == PIXFORMAT_JPEG) {
      if (psramFound()) {
        config.jpeg_quality = 25;
        config.fb_count = 2;
        config.grab_mode = CAMERA_GRAB_LATEST;
      } else {
        // Limit the frame size when PSRAM is not available
        config.frame_size = FRAMESIZE_SVGA;
        config.fb_location = CAMERA_FB_IN_DRAM;
      }
    } else {
      // Best option for face detection/recognition
      config.frame_size = FRAMESIZE_240X240;
#if CONFIG_IDF_TARGET_ESP32S3
      config.fb_count = 2;
#endif
    }

#if defined(CAMERA_MODEL_ESP_EYE)
    pinMode(13, INPUT_PULLUP);
    pinMode(14, INPUT_PULLUP);
#endif

    // camera init
    esp_err_t err = esp_camera_init(&config);
    if (err != ESP_OK) {
      Serial.printf("Camera init failed with error 0x%x\n", err);
      delay(5000);
      ESP.restart();
      return;
    }

    sensor_t *s = esp_camera_sensor_get();
    // initial sensors are flipped vertically and colors are a bit saturated
    if (s->id.PID == OV3660_PID) {
      s->set_vflip(s, 1);                   // flip it back
      s->set_brightness(s, 1);              // up the brightness just a bit
      s->set_saturation(s, -2);             // lower the saturation
      s->set_framesize(s, FRAMESIZE_QVGA);  // 320x240
      s->set_quality(s, 25);                // More JPEG compression
    }
    // drop down frame size for higher initial frame rate
    if (config.pixel_format == PIXFORMAT_JPEG) {
      s->set_framesize(s, FRAMESIZE_QVGA);
    }

#if defined(CAMERA_MODEL_M5STACK_WIDE) || defined(CAMERA_MODEL_M5STACK_ESP32CAM)
    s->set_vflip(s, 1);
    s->set_hmirror(s, 1);
#endif

#if defined(CAMERA_MODEL_ESP32S3_EYE)
    s->set_vflip(s, 1);
#endif

// Setup LED FLash if LED pin is defined in camera_pins.h
#if defined(LED_GPIO_NUM)
    setupLedFlash();
#endif

    // Initialize WiFi without blocking
    disconnectedSince = millis();
    initializeWiFi();
  }


  void loop() {
    manageWiFi();
    manageMDNS();

    // Feed watchdog after management functions complete
    if (watchdogReady) {
      esp_task_wdt_reset();
    }

    delay(200);
  }