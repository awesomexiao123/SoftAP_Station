/**
 * @file hand_detect.hpp
 * @brief Hand Detection Model Interface
 *
 * This component provides a C++ wrapper for the ESPDet hand detection model.
 * It detects hands in images and returns bounding box coordinates.
 *
 * Model: ESPDet Pico (224x224 input)
 * Output: List of detected hands with bounding boxes and confidence scores
 */

#pragma once
#include "dl_detect_base.hpp"
#include "dl_detect_espdet_postprocessor.hpp"

namespace hand_detect {

/**
 * @brief ESPDet model implementation for hand detection
 */
class ESPDet : public dl::detect::DetectImpl {
public:
    // Default detection thresholds
    static inline constexpr float default_score_thr = 0.25;  // Min confidence
    static inline constexpr float default_nms_thr = 0.5;     // NMS IoU threshold

    /**
     * @brief Construct ESPDet model
     * @param model_name Name of the .espdl model file
     * @param score_thr Confidence threshold (0.0-1.0)
     * @param nms_thr Non-max suppression IoU threshold
     */
    ESPDet(const char *model_name, float score_thr, float nms_thr);
};

} // namespace hand_detect

/**
 * @brief High-level hand detection wrapper
 *
 * Usage:
 *   HandDetect detector;
 *   auto results = detector.run(image);
 *   for (auto& hand : results) {
 *       // hand.box = [x1, y1, x2, y2]
 *       // hand.score = confidence
 *   }
 */
class HandDetect : public dl::detect::DetectWrapper {
public:
    typedef enum {
        ESPDET_PICO_224_224_HAND,  // Default: ESPDet Pico 224x224
    } model_type_t;

    /**
     * @brief Construct hand detector
     * @param model_type Which model variant to use
     * @param lazy_load If true, model loads on first inference
     */
    HandDetect(model_type_t model_type = static_cast<model_type_t>(CONFIG_DEFAULT_HAND_DETECT_MODEL),
               bool lazy_load = true);

private:
    void load_model() override;
    model_type_t m_model_type;
};
