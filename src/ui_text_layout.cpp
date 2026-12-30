#include "../include/ui_text_layout.h"

#include <algorithm>
#include <cstddef>

namespace ui_text {

namespace {

std::string trimTrailingSpaces(const std::string &s) {
    size_t end = s.size();
    while (end > 0 && s[end - 1] == ' ') {
        --end;
    }
    return s.substr(0, end);
}

std::string truncateWithEllipsis(
    const std::string &text,
    float height,
    float maxWidth,
    const MeasureWidth &measureWidth)
{
    if (measureWidth(text, height) <= maxWidth) {
        return text;
    }

    const std::string ellipsis = "...";
    if (measureWidth(ellipsis, height) > maxWidth) {
        return "";
    }

    size_t lo = 0;
    size_t hi = text.size();
    while (lo < hi) {
        const size_t mid = lo + (hi - lo + 1) / 2;
        const std::string candidate = trimTrailingSpaces(text.substr(0, mid)) + ellipsis;
        if (measureWidth(candidate, height) <= maxWidth) {
            lo = mid;
        }
        else {
            hi = mid - 1;
        }
    }

    return trimTrailingSpaces(text.substr(0, lo)) + ellipsis;
}

} /* namespace */

FittedText fitText(
    const std::string &text,
    float targetHeight,
    float maxWidth,
    const MeasureWidth &measureWidth,
    float minHeight)
{
    if (text.empty() || targetHeight <= 0.0f || maxWidth <= 0.0f) {
        return { text, targetHeight };
    }

    const float width = measureWidth(text, targetHeight);
    if (width <= maxWidth || width <= 0.0f) {
        return { text, targetHeight };
    }

    const float shrunkHeight = targetHeight * (maxWidth / width);
    if (minHeight <= 0.0f || shrunkHeight >= minHeight) {
        return { text, shrunkHeight };
    }

    const float clampedHeight = std::min(targetHeight, minHeight);
    return {
        truncateWithEllipsis(text, clampedHeight, maxWidth, measureWidth),
        clampedHeight
    };
}

FittedPair fitTextPair(
    const std::string &left,
    const std::string &right,
    float targetHeight,
    float boxWidth,
    const MeasureWidth &measureWidth,
    float minHeight,
    float gapRatio,
    float maxRightShare)
{
    if (boxWidth <= 0.0f || targetHeight <= 0.0f) {
        return { { left, targetHeight }, { right, targetHeight } };
    }

    if (left.empty()) {
        return {
            { "", targetHeight },
            fitText(right, targetHeight, boxWidth, measureWidth, 0.0f)
        };
    }

    if (right.empty()) {
        return {
            fitText(left, targetHeight, boxWidth, measureWidth, minHeight),
            { "", targetHeight }
        };
    }

    const float leftW = measureWidth(left, targetHeight);
    const float rightW = measureWidth(right, targetHeight);
    const float gapAtTarget = gapRatio * targetHeight;
    const float totalAtTarget = leftW + rightW + gapAtTarget;

    if (totalAtTarget <= boxWidth || totalAtTarget <= 0.0f) {
        return { { left, targetHeight }, { right, targetHeight } };
    }

    const float sharedHeight = targetHeight * (boxWidth / totalAtTarget);
    if (minHeight <= 0.0f || sharedHeight >= minHeight) {
        return { { left, sharedHeight }, { right, sharedHeight } };
    }

    const float clampedHeight = std::min(targetHeight, minHeight);
    const float gap = std::min(gapRatio * clampedHeight, boxWidth * 0.25f);
    const float usable = std::max(0.0f, boxWidth - gap);
    const float rightBudget = usable * maxRightShare;

    const FittedText fittedRight = (rightBudget > 0.0f)
        ? fitText(right, clampedHeight, rightBudget, measureWidth, 0.0f)
        : FittedText{ "", clampedHeight };

    const float rightActualW = measureWidth(fittedRight.text, fittedRight.height);
    const float leftBudget = std::max(0.0f, boxWidth - rightActualW - gap);
    const FittedText fittedLeft = (leftBudget > 0.0f)
        ? fitText(left, clampedHeight, leftBudget, measureWidth, clampedHeight)
        : FittedText{ "", clampedHeight };

    return { fittedLeft, fittedRight };
}

} /* namespace ui_text */
