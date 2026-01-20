/**
 * @file hand_detect.cpp
 * @brief Hand Detection Model Implementation
 */

#include "hand_detect.hpp"
#include "esp_log.h"
#include <filesystem>

// Model loading configuration based on Kconfig settings
#if CONFIG_HAND_DETECT_MODEL_IN_FLASH_RODATA
// Model embedded in flash RODATA section (fastest)
extern const uint8_t hand_detect_espdl[] asm("_binary_hand_detect_espdl_start");
static const char *path = (const char *)hand_detect_espdl;

#elif CONFIG_HAND_DETECT_MODEL_IN_FLASH_PARTITION
// Model stored in separate flash partition
static const char *path = "hand_det";

#else
// Model loaded from SD card
#if !defined(CONFIG_BSP_SD_MOUNT_POINT)
#define CONFIG_BSP_SD_MOUNT_POINT "/sdcard"
#endif
#endif

namespace hand_detect {

ESPDet::ESPDet(const char *model_name, float score_thr, float nms_thr)
{
#if !CONFIG_HAND_DETECT_MODEL_IN_SDCARD
    // Load from flash (RODATA or partition)
    m_model = new dl::Model(
        path,
        model_name,
        static_cast<fbs::model_location_type_t>(CONFIG_HAND_DETECT_MODEL_LOCATION)
    );
#else
    // Load from SD card
    auto sd_path = std::filesystem::path(CONFIG_BSP_SD_MOUNT_POINT)
                   / CONFIG_HAND_DETECT_MODEL_SDCARD_DIR
                   / model_name;
    m_model = new dl::Model(sd_path.c_str(), fbs::MODEL_LOCATION_IN_SDCARD);
#endif

    // Optimize memory usage
    m_model->minimize();

    // Configure image preprocessor
#if CONFIG_IDF_TARGET_ESP32P4
    m_image_preprocessor = new dl::image::ImagePreprocessor(
        m_model,
        {0, 0, 0},      // Mean (no subtraction)
        {255, 255, 255} // Std (scale to 0-1)
    );
#else
    // ESP32-S3: Use RGB565 for memory efficiency
    m_image_preprocessor = new dl::image::ImagePreprocessor(
        m_model,
        {0, 0, 0},
        {255, 255, 255},
        dl::image::DL_IMAGE_CAP_RGB565_BIG_ENDIAN
    );
#endif

    // Enable letterbox padding (maintains aspect ratio)
    m_image_preprocessor->enable_letterbox({114, 114, 114});  // Gray padding

    // Configure post-processor with anchor scales
    // Anchors define the detection grid at different scales
    m_postprocessor = new dl::detect::ESPDetPostProcessor(
        m_model,
        m_image_preprocessor,
        score_thr,
        nms_thr,
        10,  // Max detections
        {
            {8, 8, 4, 4},    // Small objects
            {16, 16, 8, 8},  // Medium objects
            {32, 32, 16, 16} // Large objects
        }
    );
}

} // namespace hand_detect

/* ==================== HandDetect Wrapper ==================== */

HandDetect::HandDetect(model_type_t model_type, bool lazy_load)
    : m_model_type(model_type)
{
    // Set thresholds based on model type
    switch (model_type) {
    case model_type_t::ESPDET_PICO_224_224_HAND:
        m_score_thr[0] = hand_detect::ESPDet::default_score_thr;
        m_nms_thr[0] = hand_detect::ESPDet::default_nms_thr;
        break;
    }

    if (lazy_load) {
        m_model = nullptr;  // Load on first use
    } else {
        load_model();
    }
}

void HandDetect::load_model()
{
    switch (m_model_type) {
    case model_type_t::ESPDET_PICO_224_224_HAND:
#if CONFIG_FLASH_ESPDET_PICO_224_224_HAND || CONFIG_HAND_DETECT_MODEL_IN_SDCARD
        m_model = new hand_detect::ESPDet(
            "espdet_pico_224_224_hand.espdl",
            m_score_thr[0],
            m_nms_thr[0]
        );
#else
        ESP_LOGE("hand_detect",
                 "espdet_pico_224_224_hand not enabled in menuconfig");
#endif
        break;
    }
}
