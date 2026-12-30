#ifndef ATG_ENGINE_SIM_UI_TEXT_LAYOUT_H
#define ATG_ENGINE_SIM_UI_TEXT_LAYOUT_H

#include <functional>
#include <string>

namespace ui_text {

using MeasureWidth = std::function<float(const std::string &, float)>;

struct FittedText {
    std::string text;
    float height;
};

struct FittedPair {
    FittedText left;
    FittedText right;
};

FittedText fitText(
    const std::string &text,
    float targetHeight,
    float maxWidth,
    const MeasureWidth &measureWidth,
    float minHeight = 0.0f);

FittedPair fitTextPair(
    const std::string &left,
    const std::string &right,
    float targetHeight,
    float boxWidth,
    const MeasureWidth &measureWidth,
    float minHeight = 0.0f,
    float gapRatio = 1.25f,
    float maxRightShare = 0.45f);

} /* namespace ui_text */

#endif /* ATG_ENGINE_SIM_UI_TEXT_LAYOUT_H */
