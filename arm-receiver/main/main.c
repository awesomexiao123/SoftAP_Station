/**
 * @file main.c
 * @brief Arm Receiver - HTTP Command Receiver Device
 *
 * This ESP32 application:
 * 1. Connects to the gesture-sender's WiFi Access Point
 * 2. Hosts an HTTP server to receive gesture commands
 * 3. Controls a servo motor and LED based on received commands
 *
 * Hardware:
 * - ESP32 (any variant)
 * - Servo motor on GPIO 18
 * - LED on GPIO 2
 *
 * WiFi Mode: Station (connects to gesture-sender AP)
 * HTTP Endpoint: GET /arm?cmd={command}
 */

#include <string.h>
#include <stdlib.h>

#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "freertos/event_groups.h"

#include "esp_wifi.h"
#include "esp_event.h"
#include "esp_log.h"
#include "nvs_flash.h"
#include "esp_netif.h"

#include "lwip/ip4_addr.h"

#include "esp_http_server.h"
#include "driver/gpio.h"
#include "driver/ledc.h"

static const char *TAG = "arm-receiver";

/* ==================== Configuration ==================== */

// WiFi credentials (must match gesture-sender's AP)
#define WIFI_SSID      "HAND_AP"
#define WIFI_PASS      "12345678"

// Static IP configuration
#define STATIC_IP      "192.168.4.2"   // This device's IP
#define GATEWAY_IP     "192.168.4.1"   // gesture-sender's IP
#define NETMASK        "255.255.255.0"

// Hardware pins
#define LED_GPIO       GPIO_NUM_2      // Built-in LED on most ESP32 boards
#define SERVO_GPIO     GPIO_NUM_18     // Servo signal wire

// Servo PWM configuration
#define SERVO_LEDC_CH  LEDC_CHANNEL_0
#define SERVO_LEDC_TMR LEDC_TIMER_0
#define SERVO_FREQ_HZ  50              // Standard servo frequency

/* ==================== FreeRTOS Synchronization ==================== */

static EventGroupHandle_t s_wifi_event_group;
static const int WIFI_CONNECTED_BIT = BIT0;
static esp_netif_t *s_sta_netif = NULL;

/* ==================== Servo State ==================== */

static volatile bool servo_running = false;

/* ==================== Servo Driver ==================== */

/**
 * @brief Initialize servo PWM
 *
 * Configures LEDC peripheral for 50Hz PWM output suitable for
 * standard hobby servos (500-2500us pulse width).
 */
static void servo_init(void)
{
    // Configure timer
    ledc_timer_config_t timer = {
        .speed_mode       = LEDC_LOW_SPEED_MODE,
        .timer_num        = SERVO_LEDC_TMR,
        .duty_resolution  = LEDC_TIMER_16_BIT,  // 65536 levels
        .freq_hz          = SERVO_FREQ_HZ,       // 50Hz = 20ms period
        .clk_cfg          = LEDC_AUTO_CLK
    };
    ledc_timer_config(&timer);

    // Configure channel
    ledc_channel_config_t ch = {
        .gpio_num   = SERVO_GPIO,
        .speed_mode = LEDC_LOW_SPEED_MODE,
        .channel    = SERVO_LEDC_CH,
        .timer_sel  = SERVO_LEDC_TMR,
        .duty       = 0,
        .hpoint     = 0
    };
    ledc_channel_config(&ch);
}

/**
 * @brief Set servo angle
 * @param angle Angle in degrees (0-180)
 *
 * Converts angle to PWM duty cycle:
 * - 0 degrees   = 500us pulse  (2.5% duty at 50Hz)
 * - 90 degrees  = 1500us pulse (7.5% duty at 50Hz)
 * - 180 degrees = 2500us pulse (12.5% duty at 50Hz)
 */
static void servo_set_angle(float angle)
{
    // Pulse width range in microseconds
    const float min_us = 500.0f;   // 0 degrees
    const float max_us = 2500.0f;  // 180 degrees

    // Clamp angle to valid range
    if (angle < 0) angle = 0;
    if (angle > 180) angle = 180;

    // Calculate pulse width
    float us = min_us + (angle / 180.0f) * (max_us - min_us);

    // Convert to duty cycle (16-bit resolution, 20ms period)
    uint32_t duty = (uint32_t)((us / 20000.0f) * 65535);

    ledc_set_duty(LEDC_LOW_SPEED_MODE, SERVO_LEDC_CH, duty);
    ledc_update_duty(LEDC_LOW_SPEED_MODE, SERVO_LEDC_CH);
}

/* ==================== Servo Movement Task ==================== */

/**
 * @brief Servo oscillation task
 *
 * When servo_running is true, continuously oscillates the servo
 * between 60 and 90 degrees at 500ms intervals.
 */
static void servo_task(void *arg)
{
    bool to_90 = true;

    while (1) {
        if (servo_running) {
            servo_set_angle(to_90 ? 90 : 60);
            to_90 = !to_90;
            vTaskDelay(pdMS_TO_TICKS(500));
        } else {
            vTaskDelay(pdMS_TO_TICKS(100));
        }
    }
}

/* ==================== Command Processing ==================== */

/**
 * @brief Process received command
 * @param cmd Command string from HTTP request
 *
 * Supported commands:
 * - "five", "ok" : Turn LED ON, start servo oscillation
 * - "two", "stop": Turn LED OFF, stop servo
 */
static void apply_cmd(const char *cmd)
{
    if (!cmd || !cmd[0]) return;

    ESP_LOGI(TAG, "Received command: %s", cmd);

    if (strcmp(cmd, "five") == 0 || strcmp(cmd, "ok") == 0) {
        // Start action: LED on, servo moving
        gpio_set_level(LED_GPIO, 1);
        servo_running = true;
        ESP_LOGI(TAG, "Action: START (LED=ON, Servo=MOVING)");
    }
    else if (strcmp(cmd, "two") == 0 || strcmp(cmd, "stop") == 0) {
        // Stop action: LED off, servo stopped
        gpio_set_level(LED_GPIO, 0);
        servo_running = false;
        ESP_LOGI(TAG, "Action: STOP (LED=OFF, Servo=STOPPED)");
    }
    else {
        ESP_LOGW(TAG, "Unknown command: %s", cmd);
    }
}

/* ==================== HTTP Server ==================== */

/**
 * @brief HTTP GET /arm handler
 *
 * Parses the 'cmd' query parameter and applies the command.
 * Returns "OK: cmd={value}" on success.
 */
static esp_err_t arm_handler(httpd_req_t *req)
{
    char query[128] = {0};
    char cmd[32] = {0};

    // Parse query string
    if (httpd_req_get_url_query_str(req, query, sizeof(query)) == ESP_OK) {
        httpd_query_key_value(query, "cmd", cmd, sizeof(cmd));
        apply_cmd(cmd);
    }

    // Send response
    char resp[64];
    snprintf(resp, sizeof(resp), "OK: cmd=%s\n", cmd[0] ? cmd : "(none)");
    httpd_resp_send(req, resp, HTTPD_RESP_USE_STRLEN);
    return ESP_OK;
}

/**
 * @brief Start HTTP server
 *
 * Registers the /arm endpoint handler.
 */
static void start_webserver(void)
{
    httpd_config_t config = HTTPD_DEFAULT_CONFIG();
    config.lru_purge_enable = true;

    httpd_handle_t server = NULL;
    ESP_ERROR_CHECK(httpd_start(&server, &config));

    // Register /arm endpoint
    httpd_uri_t arm_uri = {
        .uri      = "/arm",
        .method   = HTTP_GET,
        .handler  = arm_handler
    };
    ESP_ERROR_CHECK(httpd_register_uri_handler(server, &arm_uri));

    ESP_LOGI(TAG, "HTTP server started on port 80");
    ESP_LOGI(TAG, "Endpoint: GET /arm?cmd={five|ok|two|stop}");
}

/* ==================== WiFi Station ==================== */

/**
 * @brief WiFi event handler
 */
static void wifi_event_handler(void *arg,
                               esp_event_base_t event_base,
                               int32_t event_id,
                               void *event_data)
{
    if (event_base == WIFI_EVENT && event_id == WIFI_EVENT_STA_START) {
        esp_wifi_connect();
    }
    else if (event_base == WIFI_EVENT && event_id == WIFI_EVENT_STA_DISCONNECTED) {
        ESP_LOGW(TAG, "WiFi disconnected, reconnecting...");
        esp_wifi_connect();
    }
    else if (event_base == IP_EVENT && event_id == IP_EVENT_STA_GOT_IP) {
        ip_event_got_ip_t *event = (ip_event_got_ip_t *)event_data;
        ESP_LOGI(TAG, "Connected! IP: " IPSTR, IP2STR(&event->ip_info.ip));
        xEventGroupSetBits(s_wifi_event_group, WIFI_CONNECTED_BIT);
    }
}

/**
 * @brief Configure static IP address
 */
static void set_static_ip(void)
{
    esp_netif_dhcpc_stop(s_sta_netif);

    esp_netif_ip_info_t ip_info = {};
    IP4_ADDR(&ip_info.ip, 192, 168, 4, 2);       // This device
    IP4_ADDR(&ip_info.gw, 192, 168, 4, 1);       // Gateway (gesture-sender)
    IP4_ADDR(&ip_info.netmask, 255, 255, 255, 0);

    ESP_ERROR_CHECK(esp_netif_set_ip_info(s_sta_netif, &ip_info));
    ESP_LOGI(TAG, "Static IP configured: 192.168.4.2");
}

/**
 * @brief Initialize WiFi in station mode
 */
static void wifi_init_sta(void)
{
    s_wifi_event_group = xEventGroupCreate();

    ESP_ERROR_CHECK(esp_netif_init());
    ESP_ERROR_CHECK(esp_event_loop_create_default());

    s_sta_netif = esp_netif_create_default_wifi_sta();

    wifi_init_config_t cfg = WIFI_INIT_CONFIG_DEFAULT();
    ESP_ERROR_CHECK(esp_wifi_init(&cfg));

    // Register event handlers
    ESP_ERROR_CHECK(esp_event_handler_register(
        WIFI_EVENT, ESP_EVENT_ANY_ID, &wifi_event_handler, NULL));
    ESP_ERROR_CHECK(esp_event_handler_register(
        IP_EVENT, IP_EVENT_STA_GOT_IP, &wifi_event_handler, NULL));

    // Configure WiFi
    wifi_config_t wifi_config = {};
    strcpy((char *)wifi_config.sta.ssid, WIFI_SSID);
    strcpy((char *)wifi_config.sta.password, WIFI_PASS);
    wifi_config.sta.threshold.authmode = WIFI_AUTH_WPA_PSK;

    ESP_ERROR_CHECK(esp_wifi_set_mode(WIFI_MODE_STA));
    ESP_ERROR_CHECK(esp_wifi_set_config(WIFI_IF_STA, &wifi_config));
    ESP_ERROR_CHECK(esp_wifi_start());

    ESP_LOGI(TAG, "Connecting to WiFi SSID: %s", WIFI_SSID);

    // Wait for connection
    xEventGroupWaitBits(s_wifi_event_group, WIFI_CONNECTED_BIT,
                        pdFALSE, pdTRUE, portMAX_DELAY);

    // Set static IP after connection
    set_static_ip();
}

/* ==================== Application Entry Point ==================== */

void app_main(void)
{
    ESP_LOGI(TAG, "=== Arm Receiver Starting ===");

    // Initialize NVS (required for WiFi)
    ESP_ERROR_CHECK(nvs_flash_init());

    // Configure LED GPIO
    gpio_config_t io = {
        .pin_bit_mask = 1ULL << LED_GPIO,
        .mode = GPIO_MODE_OUTPUT
    };
    gpio_config(&io);
    gpio_set_level(LED_GPIO, 0);
    ESP_LOGI(TAG, "LED configured on GPIO %d", LED_GPIO);

    // Initialize servo
    servo_init();
    servo_set_angle(60);  // Start at 60 degrees
    ESP_LOGI(TAG, "Servo configured on GPIO %d", SERVO_GPIO);

    // Start servo task
    xTaskCreate(servo_task, "servo_task", 2048, NULL, 5, NULL);

    // Connect to WiFi
    ESP_LOGI(TAG, "Connecting to gesture-sender AP...");
    wifi_init_sta();

    // Start HTTP server
    start_webserver();

    ESP_LOGI(TAG, "=== Arm Receiver Ready ===");
    ESP_LOGI(TAG, "Waiting for commands at http://192.168.4.2/arm?cmd=...");

    // Main loop (idle)
    while (true) {
        vTaskDelay(pdMS_TO_TICKS(1000));
    }
}
