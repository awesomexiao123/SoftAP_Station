/**
 * @file hand_gesture_recognition.hpp
 * @brief Hand Gesture Classification Model Interface
 *
 * This component provides a C++ wrapper for the MobileNetV2 gesture classifier.
 * It classifies detected hand regions into gesture categories.
 *
 * Model: MobileNetV2 0.5x (128x128 input)
 * Output: Gesture class name and confidence score
 *
 * Supported Gestures:
 * - FIVE / five   - Open hand (5 fingers)
 * - TWO / two     - Peace sign (2 fingers)
 * - OK / ok       - OK gesture (thumb + index circle)
 * - And others depending on training data
 */

#pragma once
#include "dl_cls_base.hpp"
#include "dl_detect_define.hpp"
#include "hand_gesture_cls_postprocessor.hpp"

namespace hand_gesture_recognition {

/**
 * @brief MobileNetV2 model implementation for gesture classification
 */
class MobileNetV2 : public dl::cls::ClsImpl {
public:
    static inline constexpr int default_topk = 1;  // Return top-1 prediction
    static inline constexpr float default_score_thr = std::numeric_limits<float>::lowest();

    /**
     * @brief Construct MobileNetV2 classifier
     * @param model_name Name of the .espdl model file
     * @param topk Number of top predictions to return
     * @param score_thr Minimum confidence threshold
     */
    MobileNetV2(const char *model_name, int topk, float score_thr);

    /**
     * @brief Run classification on a cropped region
     * @param img Full image
     * @param crop_area Region to classify [x1, y1, x2, y2]
     * @return Classification results
     */
    std::vector<dl::cls::result_t> run_crop(const dl::image::img_t &img,
                                            const std::vector<int> &crop_area);
};

} // namespace hand_gesture_recognition

/**
 * @brief High-level gesture classification wrapper
 *
 * Usage:
 *   HandGestureCls classifier;
 *   auto results = classifier.run(image);
 *   for (auto& gesture : results) {
 *       printf("Gesture: %s (%.2f)\n", gesture.cat_name, gesture.score);
 *   }
 */
class HandGestureCls : public dl::cls::ClsWrapper {
public:
    typedef enum {
        MOBILENETV2_0_5_S8_V1  // MobileNetV2 0.5x width, 8-bit quantized
    } model_type_t;

    /**
     * @brief Construct gesture classifier
     * @param model_type Which model variant to use
     * @param lazy_load If true, model loads on first inference
     */
    HandGestureCls(model_type_t model_type = static_cast<model_type_t>(CONFIG_DEFAULT_HAND_GESTURE_CLS_MODEL),
                   bool lazy_load = true);

    /**
     * @brief Run classification on a cropped region
     */
    std::vector<dl::cls::result_t> run_crop(const dl::image::img_t &img,
                                            const std::vector<int> &crop_area);

private:
    hand_gesture_recognition::MobileNetV2 *m_cls_model;
    void load_model();
    model_type_t m_model_type;
};

/**
 * @brief Complete hand gesture recognition pipeline
 *
 * Combines hand detection results with gesture classification.
 * For each detected hand bounding box, classifies the gesture.
 *
 * Usage:
 *   HandDetect detector;
 *   HandGestureRecognizer recognizer;
 *
 *   auto hands = detector.run(image);
 *   auto gestures = recognizer.recognize(image, hands);
 *
 *   for (auto& g : gestures) {
 *       printf("Detected: %s (%.2f)\n", g.cat_name, g.score);
 *   }
 */
class HandGestureRecognizer {
private:
    HandGestureCls m_cls;

public:
    /**
     * @brief Construct recognizer with specified model
     */
    HandGestureRecognizer(HandGestureCls::model_type_t model_type =
                              static_cast<HandGestureCls::model_type_t>(CONFIG_DEFAULT_HAND_GESTURE_CLS_MODEL));

    /**
     * @brief Recognize gestures from detected hands
     * @param img Source image
     * @param detect_res Detection results from HandDetect
     * @return Classification results for each detected hand
     */
    std::vector<dl::cls::result_t> recognize(const dl::image::img_t &img,
                                             const std::list<dl::detect::result_t> &detect_res);
};
