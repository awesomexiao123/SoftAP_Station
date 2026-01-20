# Main component CMakeLists.txt for gesture-sender

set(src_dirs .)
set(include_dirs .)

set(requires
    # ML model components
    hand_gesture_recognition

    # System components
    nvs_flash

    # WiFi and networking
    esp_wifi
    esp_event
    esp_netif
    esp_http_client

    # Camera driver
    esp32-camera
)

# Board support package for ESP32-S3
if(IDF_TARGET STREQUAL "esp32s3")
    list(APPEND requires
        esp32_s3_eye_noglib
        esp_lcd
    )
endif()

idf_component_register(
    SRC_DIRS       ${src_dirs}
    INCLUDE_DIRS   ${include_dirs}
    REQUIRES       ${requires}
)
