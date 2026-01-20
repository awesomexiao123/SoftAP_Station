/**
 * @file hand_gesture_recognition.cpp
 * @brief Hand Gesture Classification Implementation
 */

#include "hand_gesture_recognition.hpp"
#include <filesystem>

// Model loading configuration based on Kconfig settings
#if CONFIG_HAND_GESTURE_CLS_MODEL_IN_FLASH_RODATA
// Model embedded in flash RODATA section
extern const uint8_t hand_gesture_cls_espdl[] asm("_binary_hand_gesture_cls_espdl_start");
static const char *path = (const char *)hand_gesture_cls_espdl;

#elif CONFIG_HAND_GESTURE_CLS_MODEL_IN_FLASH_PARTITION
// Model stored in separate flash partition
static const char *path = "hand_gesture_cls";

#else
// Model loaded from SD card
#if !defined(CONFIG_BSP_SD_MOUNT_POINT)
#define CONFIG_BSP_SD_MOUNT_POINT "/sdcard"
#endif
#endif

namespace hand_gesture_recognition {

MobileNetV2::MobileNetV2(const char *model_name, int topk, float score_thr)
{
#if !CONFIG_HAND_GESTURE_CLS_MODEL_IN_SDCARD
    // Load from flash (RODATA or partition)
    m_model = new dl::Model(
        path,
        model_name,
        static_cast<fbs::model_location_type_t>(CONFIG_HAND_GESTURE_CLS_MODEL_LOCATION)
    );
#else
    // Load from SD card
    auto sd_path = std::filesystem::path(CONFIG_BSP_SD_MOUNT_POINT)
                   / CONFIG_HAND_GESTURE_CLS_MODEL_SDCARD_DIR
                   / model_name;
    m_model = new dl::Model(sd_path, fbs::MODEL_LOCATION_IN_SDCARD);
#endif

    // Optimize memory usage
    m_model->minimize();

    // Configure image preprocessor with ImageNet normalization
    // These values normalize images to match the training distribution
#if CONFIG_IDF_TARGET_ESP32P4
    m_image_preprocessor = new dl::image::ImagePreprocessor(
        m_model,
        {123.675, 116.28, 103.53},   // Mean (ImageNet RGB)
        {58.395, 57.12, 57.375}      // Std (ImageNet RGB)
    );
#else
    // ESP32-S3: Use RGB565 for memory efficiency
    m_image_preprocessor = new dl::image::ImagePreprocessor(
        m_model,
        {123.675, 116.28, 103.53},
        {58.395, 57.12, 57.375},
        dl::image::DL_IMAGE_CAP_RGB565_BIG_ENDIAN
    );
#endif

    // Configure post-processor for gesture classification
    m_postprocessor = new dl::cls::HandGestureClsPostprocessor(
        m_model,
        topk,
        std::numeric_limits<float>::lowest(),
        true  // Enable softmax
    );
}

std::vector<dl::cls::result_t> MobileNetV2::run_crop(
    const dl::image::img_t &img,
    const std::vector<int> &crop_area)
{
    DL_LOG_INFER_LATENCY_INIT();

    // Preprocess: crop, resize, normalize
    DL_LOG_INFER_LATENCY_START();
    m_image_preprocessor->preprocess(img, crop_area);
    DL_LOG_INFER_LATENCY_END_PRINT("cls", "pre");

    // Run inference
    DL_LOG_INFER_LATENCY_START();
    m_model->run();
    DL_LOG_INFER_LATENCY_END_PRINT("cls", "model");

    // Post-process: softmax, top-k
    DL_LOG_INFER_LATENCY_START();
    std::vector<dl::cls::result_t> results = m_postprocessor->postprocess();
    DL_LOG_INFER_LATENCY_END_PRINT("cls", "post");

    return results;
}

} // namespace hand_gesture_recognition

/* ==================== HandGestureCls Wrapper ==================== */

HandGestureCls::HandGestureCls(model_type_t model_type, bool lazy_load)
    : m_model_type(model_type)
{
    // Set defaults based on model type
    switch (model_type) {
    case model_type_t::MOBILENETV2_0_5_S8_V1:
        m_topk = hand_gesture_recognition::MobileNetV2::default_topk;
        m_score_thr = hand_gesture_recognition::MobileNetV2::default_score_thr;
        break;
    }

    if (lazy_load) {
        m_cls_model = nullptr;
    } else {
        load_model();
    }
}

void HandGestureCls::load_model()
{
    switch (m_model_type) {
    case model_type_t::MOBILENETV2_0_5_S8_V1:
#if CONFIG_FLASH_HAND_GESTURE_CLS_MOBILENETV2_0_5_S8_V1 || CONFIG_HAND_GESTURE_CLS_MODEL_IN_SDCARD
        m_cls_model = new hand_gesture_recognition::MobileNetV2(
            "mobilenetv2_0_5_128_128_gesture.espdl",
            m_topk,
            m_score_thr
        );
#else
        ESP_LOGE("hand_gesture_cls",
                 "mobilenetv2_0_5_128_128_gesture not enabled in menuconfig");
#endif
        break;
    default:
        ESP_LOGE("hand_gesture_cls", "Unknown model type");
    }
    this->m_model = m_cls_model;
}

std::vector<dl::cls::result_t> HandGestureCls::run_crop(
    const dl::image::img_t &img,
    const std::vector<int> &crop_area)
{
    if (!m_cls_model) {
        ESP_LOGW("hand_gesture_cls", "Model not loaded, loading now...");
        load_model();
    }
    return m_cls_model->run_crop(img, crop_area);
}

/* ==================== HandGestureRecognizer ==================== */

HandGestureRecognizer::HandGestureRecognizer(HandGestureCls::model_type_t model_type)
    : m_cls(model_type)
{
}

std::vector<dl::cls::result_t> HandGestureRecognizer::recognize(
    const dl::image::img_t &img,
    const std::list<dl::detect::result_t> &detect_res)
{
    std::vector<dl::cls::result_t> results;

    if (detect_res.empty()) {
        ESP_LOGW("HandGestureRecognizer", "No hands detected, skipping classification");
        return {};
    }

    results.reserve(detect_res.size());

    // Classify each detected hand
    for (const auto &hand : detect_res) {
        // Extract bounding box
        std::vector<int> crop_area = {
            hand.box[0],  // x1
            hand.box[1],  // y1
            hand.box[2],  // x2
            hand.box[3]   // y2
        };

        // Run classification on cropped region
        auto res = m_cls.run_crop(img, crop_area);
        results.insert(results.end(), res.begin(), res.end());
    }

    return results;
}
