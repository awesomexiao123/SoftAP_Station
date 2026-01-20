/**
 * @file main.cpp
 * @brief Hand Gesture Recognition - Sender Device
 *
 * This ESP32-S3 application:
 * 1. Creates a WiFi Access Point (SoftAP)
 * 2. Captures live camera frames
 * 3. Detects hands using ESPDet neural network
 * 4. Classifies hand gestures using MobileNetV2
 * 5. Sends recognized gestures via HTTP to the arm-receiver device
 *
 * Hardware: XIAO ESP32S3 Sense with OV2640 camera
 * WiFi Mode: Access Point (192.168.4.1)
 * Target Device: arm-receiver at 192.168.4.2:80
 */

#include <cstring>
#include <list>

#include "freertos/FreeRTOS.h"
#include "freertos/task.h"

#include "esp_log.h"
#include "esp_err.h"
#include "nvs_flash.h"

#include "esp_wifi.h"
#include "esp_event.h"
#include "esp_netif.h"

#include "esp_camera.h"
#include "esp_http_client.h"

#include "dl_image.hpp"
#include "dl_image_jpeg.hpp"
#include "hand_detect.hpp"
#include "hand_gesture_recognition.hpp"

#include "camera_pins.h"

static const char *TAG = "gesture-sender";

/* ==================== Configuration ==================== */

// WiFi Access Point settings
#define WIFI_SSID      "HAND_AP"      // Network name
#define WIFI_PASS      "12345678"     // Network password
#define WIFI_CHANNEL   1              // WiFi channel
#define MAX_STA_CONN   2              // Max connected stations

// HTTP target (arm-receiver device)
#define RECEIVER_IP    "192.168.4.2"  // arm-receiver's IP address
#define RECEIVER_PORT  80             // arm-receiver's HTTP port

// Recognition settings
#define CONFIDENCE_THRESHOLD  0.80f   // Minimum confidence to trigger action
#define INFERENCE_INTERVAL_MS 500     // Time between inferences (2 FPS)

/* ==================== WiFi SoftAP Setup ==================== */

static void wifi_init_softap(void)
{
    ESP_ERROR_CHECK(nvs_flash_init());
    ESP_ERROR_CHECK(esp_netif_init());
    ESP_ERROR_CHECK(esp_event_loop_create_default());

    esp_netif_create_default_wifi_ap();

    wifi_init_config_t cfg = WIFI_INIT_CONFIG_DEFAULT();
    ESP_ERROR_CHECK(esp_wifi_init(&cfg));

    wifi_config_t wifi_config = {};
    strcpy((char *)wifi_config.ap.ssid, WIFI_SSID);
    strcpy((char *)wifi_config.ap.password, WIFI_PASS);

    wifi_config.ap.ssid_len       = strlen(WIFI_SSID);
    wifi_config.ap.channel        = WIFI_CHANNEL;
    wifi_config.ap.max_connection = MAX_STA_CONN;
    wifi_config.ap.authmode       = WIFI_AUTH_WPA_WPA2_PSK;

    if (strlen(WIFI_PASS) == 0) {
        wifi_config.ap.authmode = WIFI_AUTH_OPEN;
    }

    ESP_ERROR_CHECK(esp_wifi_set_mode(WIFI_MODE_AP));
    ESP_ERROR_CHECK(esp_wifi_set_config(WIFI_IF_AP, &wifi_config));
    ESP_ERROR_CHECK(esp_wifi_start());

    ESP_LOGI(TAG, "WiFi AP started: SSID=%s, IP=192.168.4.1", WIFI_SSID);
}

/* ==================== Camera Setup ==================== */

static esp_err_t init_camera()
{
    camera_config_t config = {};

    // LEDC (PWM) settings for camera clock
    config.ledc_channel = LEDC_CHANNEL_0;
    config.ledc_timer   = LEDC_TIMER_0;

    // Data pins (directly from camera sensor)
    config.pin_d0 = Y2_GPIO_NUM;
    config.pin_d1 = Y3_GPIO_NUM;
    config.pin_d2 = Y4_GPIO_NUM;
    config.pin_d3 = Y5_GPIO_NUM;
    config.pin_d4 = Y6_GPIO_NUM;
    config.pin_d5 = Y7_GPIO_NUM;
    config.pin_d6 = Y8_GPIO_NUM;
    config.pin_d7 = Y9_GPIO_NUM;

    // Control pins
    config.pin_xclk     = XCLK_GPIO_NUM;   // External clock
    config.pin_pclk     = PCLK_GPIO_NUM;   // Pixel clock
    config.pin_vsync    = VSYNC_GPIO_NUM;  // Vertical sync
    config.pin_href     = HREF_GPIO_NUM;   // Horizontal reference
    config.pin_sccb_sda = SIOD_GPIO_NUM;   // I2C data
    config.pin_sccb_scl = SIOC_GPIO_NUM;   // I2C clock
    config.pin_pwdn     = PWDN_GPIO_NUM;   // Power down (unused)
    config.pin_reset    = RESET_GPIO_NUM;  // Reset (unused)

    // Image settings
    config.xclk_freq_hz = 16000000;        // 16MHz camera clock
    config.pixel_format = PIXFORMAT_JPEG;  // JPEG output (compressed)
    config.frame_size   = FRAMESIZE_240X240;  // 240x240 square image
    config.jpeg_quality = 15;              // JPEG quality (lower = better)
    config.fb_count     = 2;               // Double buffering

    return esp_camera_init(&config);
}

/* ==================== HTTP Command Sender ==================== */

static void send_http_cmd(const char *cmd)
{
    char url[128];
    snprintf(url, sizeof(url), "http://%s:%d/arm?cmd=%s",
             RECEIVER_IP, RECEIVER_PORT, cmd);

    esp_http_client_config_t cfg = {};
    cfg.url = url;
    cfg.method = HTTP_METHOD_GET;
    cfg.timeout_ms = 1500;

    esp_http_client_handle_t client = esp_http_client_init(&cfg);
    if (!client) return;

    esp_err_t err = esp_http_client_perform(client);
    if (err == ESP_OK) {
        ESP_LOGI(TAG, "HTTP sent: %s", cmd);
    } else {
        ESP_LOGW(TAG, "HTTP failed: %s", esp_err_to_name(err));
    }

    esp_http_client_cleanup(client);
}

/* ==================== Gesture Event Handler ==================== */

static void on_gesture_event(const char *name, float score)
{
    // Only trigger on high-confidence detections
    if (score < CONFIDENCE_THRESHOLD) return;

    ESP_LOGI(TAG, "GESTURE: %s (confidence: %.2f)", name, score);

    // Map gestures to HTTP commands
    // Note: Model outputs both uppercase and lowercase names
    if (!strcmp(name, "FIVE") || !strcmp(name, "five")) {
        send_http_cmd("five");
    } else if (!strcmp(name, "TWO") || !strcmp(name, "two")) {
        send_http_cmd("two");
    } else if (!strcmp(name, "OK") || !strcmp(name, "ok")) {
        send_http_cmd("ok");
    }
}

/* ==================== Main Recognition Task ==================== */

static void hand_gesture_task(void *arg)
{
    // Suppress verbose logging from ML libraries
    esp_log_level_set("HandGestureRecognizer", ESP_LOG_ERROR);

    // Create model instances (lazy loading enabled)
    HandDetect *hand_detect = new HandDetect();
    HandGestureRecognizer *gesture =
        new HandGestureRecognizer(HandGestureCls::MOBILENETV2_0_5_S8_V1);

    // Warm-up inference: pre-load models into memory
    {
        camera_fb_t *fb = esp_camera_fb_get();
        if (fb) {
            dl::image::jpeg_img_t jpeg = {.data = fb->buf, .data_len = fb->len};
            auto rgb = dl::image::sw_decode_jpeg(jpeg, dl::image::DL_IMAGE_PIX_TYPE_RGB888);
            esp_camera_fb_return(fb);
            if (rgb.data) {
                auto det = hand_detect->run(rgb);
                (void)gesture->recognize(rgb, det);
                heap_caps_free(rgb.data);
            }
        }
    }

    ESP_LOGI(TAG, "Models loaded, starting recognition loop");

    // Main recognition loop
    const TickType_t infer_period = pdMS_TO_TICKS(INFERENCE_INTERVAL_MS);
    TickType_t last = xTaskGetTickCount();

    while (true) {
        // Get latest frame (drop old frames to avoid lag)
        camera_fb_t *fb = nullptr;
        for (int i = 0; i < 2; i++) {
            camera_fb_t *tmp = esp_camera_fb_get();
            if (tmp) {
                if (fb) esp_camera_fb_return(fb);
                fb = tmp;
            }
        }

        if (!fb) {
            vTaskDelay(pdMS_TO_TICKS(50));
            continue;
        }

        // Decode JPEG to RGB888
        dl::image::jpeg_img_t jpeg = {.data = fb->buf, .data_len = fb->len};
        auto rgb = dl::image::sw_decode_jpeg(jpeg, dl::image::DL_IMAGE_PIX_TYPE_RGB888);
        esp_camera_fb_return(fb);

        if (!rgb.data) {
            vTaskDelayUntil(&last, infer_period);
            continue;
        }

        // Run detection and classification
        auto det = hand_detect->run(rgb);      // Find hands
        auto cls = gesture->recognize(rgb, det); // Classify gestures

        // Process results
        for (auto &res : cls) {
            on_gesture_event(res.cat_name, res.score);
        }

        heap_caps_free(rgb.data);

        // Maintain frame rate
        vTaskDelayUntil(&last, infer_period);
    }
}

/* ==================== Application Entry Point ==================== */

extern "C" void app_main(void)
{
    // Configure logging levels
    esp_log_level_set("*", ESP_LOG_INFO);
    esp_log_level_set("HandGestureRecognizer", ESP_LOG_ERROR);
    esp_log_level_set("hand_gesture_cls", ESP_LOG_WARN);
    esp_log_level_set("dl::Model", ESP_LOG_WARN);

    ESP_LOGI(TAG, "=== Gesture Sender Starting ===");

    // Initialize WiFi Access Point
    ESP_LOGI(TAG, "Starting WiFi AP...");
    wifi_init_softap();

    // Initialize camera
    ESP_LOGI(TAG, "Initializing camera...");
    ESP_ERROR_CHECK(init_camera());
    ESP_LOGI(TAG, "Camera ready");

    // Camera warm-up (discard first few frames)
    for (int i = 0; i < 5; ++i) {
        camera_fb_t *fb = esp_camera_fb_get();
        if (fb) esp_camera_fb_return(fb);
        vTaskDelay(pdMS_TO_TICKS(50));
    }

    // Start recognition task on CPU0 (CPU1 reserved for WiFi)
    xTaskCreatePinnedToCore(
        hand_gesture_task,
        "gesture_task",
        12 * 1024,           // 12KB stack
        nullptr,
        5,                   // Priority 5
        nullptr,
        0                    // CPU0
    );

    ESP_LOGI(TAG, "=== Gesture Sender Ready ===");
}
