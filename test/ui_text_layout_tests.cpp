#include <gtest/gtest.h>

#include "../include/ui_text_layout.h"

#include <string>

namespace {

// Monospace-like linear width function modeled on Silkscreen (~0.625 * height per char).
float linearMeasure(const std::string &text, float height) {
    return static_cast<float>(text.size()) * height * 0.625f;
}

} /* namespace */

TEST(UiTextLayoutTests, KeepsTextUnchangedWhenItAlreadyFits) {
    const ui_text::FittedText fitted = ui_text::fitText(
        "Kohler CH750", 24.0f, 300.0f, linearMeasure);

    EXPECT_EQ(fitted.text, "Kohler CH750");
    EXPECT_FLOAT_EQ(fitted.height, 24.0f);
}

TEST(UiTextLayoutTests, ShrinksTextToFitMaxWidth) {
    // 17 chars * 24 * 0.625 = 255 px wide -> must shrink to fit 150 px.
    const ui_text::FittedText fitted = ui_text::fitText(
        "MANIFOLD PRESSURE", 24.0f, 150.0f, linearMeasure);

    EXPECT_EQ(fitted.text, "MANIFOLD PRESSURE");
    EXPECT_LT(fitted.height, 24.0f);
    EXPECT_LE(linearMeasure(fitted.text, fitted.height), 150.0f + 1e-3f);
    EXPECT_NEAR(linearMeasure(fitted.text, fitted.height), 150.0f, 1e-2f);
}

TEST(UiTextLayoutTests, TruncatesWithEllipsisBelowMinimumHeight) {
    // At minHeight = 12, each char is 7.5 px wide; 100 px fits at most 13 chars total.
    const ui_text::FittedText fitted = ui_text::fitText(
        "Hold on standby [enable dyno]", 24.0f, 100.0f, linearMeasure, 12.0f);

    EXPECT_FLOAT_EQ(fitted.height, 12.0f);
    EXPECT_LE(linearMeasure(fitted.text, fitted.height), 100.0f + 1e-3f);
    ASSERT_GE(fitted.text.size(), 3u);
    EXPECT_EQ(fitted.text.substr(fitted.text.size() - 3), "...");
    // No trailing space right before "..."
    if (fitted.text.size() > 3) {
        EXPECT_NE(fitted.text[fitted.text.size() - 4], ' ');
    }
}

TEST(UiTextLayoutTests, HandlesDegenerateAndTinyBounds) {
    const ui_text::FittedText unconstrained = ui_text::fitText(
        "n", 12.0f, 0.0f, linearMeasure);
    EXPECT_EQ(unconstrained.text, "n");
    EXPECT_FLOAT_EQ(unconstrained.height, 12.0f);

    const ui_text::FittedText empty = ui_text::fitText(
        "", 24.0f, 100.0f, linearMeasure, 12.0f);
    EXPECT_EQ(empty.text, "");
    EXPECT_FLOAT_EQ(empty.height, 24.0f);

    // Too narrow even for "..." at minHeight = 12 (3 * 7.5 = 22.5 px > 10 px)
    const ui_text::FittedText tiny = ui_text::fitText(
        "Hello", 24.0f, 10.0f, linearMeasure, 12.0f);
    EXPECT_EQ(tiny.text, "");
}

TEST(UiTextLayoutTests, PairKeepsShortEngineNameAndDisplacementUnchanged) {
    const ui_text::FittedPair pair = ui_text::fitTextPair(
        "Kohler CH750", "747 cc -- 46 CI", 24.0f, 620.0f, linearMeasure, 12.0f);

    EXPECT_EQ(pair.left.text, "Kohler CH750");
    EXPECT_EQ(pair.right.text, "747 cc -- 46 CI");
    EXPECT_FLOAT_EQ(pair.left.height, 24.0f);
    EXPECT_FLOAT_EQ(pair.right.height, 24.0f);
}

TEST(UiTextLayoutTests, PairFitsLongIssue7EngineNamesWithoutOverlap) {
    const struct {
        const char *name;
        const char *displacement;
    } cases[] = {
        { "Ford 4.0L SOHC V6 (2007 Mustang)", "4.0 L -- 244 CI" },
        { "Merlin V-1650-9 [V12] (NA)", "27.0 L -- 1649 CI" },
        { "Generic Odd-fire V6 (Common Rod Jnl.)", "3.5 L -- 214 CI" },
    };

    for (const auto &c : cases) {
        const ui_text::FittedPair pair = ui_text::fitTextPair(
            c.name, c.displacement, 24.0f, 620.0f, linearMeasure, 12.0f);

        EXPECT_EQ(pair.left.text, c.name);
        EXPECT_EQ(pair.right.text, c.displacement);
        EXPECT_FLOAT_EQ(pair.left.height, pair.right.height);
        EXPECT_GE(pair.left.height, 12.0f);

        const float leftW = linearMeasure(pair.left.text, pair.left.height);
        const float rightW = linearMeasure(pair.right.text, pair.right.height);
        const float minGap = 1.25f * pair.left.height;
        EXPECT_LE(leftW + minGap + rightW, 620.0f + 1e-2f) << c.name;
    }
}

TEST(UiTextLayoutTests, PairEllipsizesExtremeNameAndPreservesDisplacement) {
    const std::string veryLongName =
        "Very Long Custom Engine Name That Somebody Wrote In Their Engine Script";
    const std::string displacement = "4.0 L -- 244 CI";

    const ui_text::FittedPair pair = ui_text::fitTextPair(
        veryLongName, displacement, 24.0f, 320.0f, linearMeasure, 12.0f);

    EXPECT_EQ(pair.right.text, displacement);
    EXPECT_FLOAT_EQ(pair.left.height, 12.0f);
    ASSERT_GE(pair.left.text.size(), 3u);
    EXPECT_EQ(pair.left.text.substr(pair.left.text.size() - 3), "...");

    const float leftW = linearMeasure(pair.left.text, pair.left.height);
    const float rightW = linearMeasure(pair.right.text, pair.right.height);
    const float minGap = 1.25f * pair.left.height;
    EXPECT_LE(leftW + minGap + rightW, 320.0f + 1e-2f);
}

TEST(UiTextLayoutTests, PairNeverLetsDisplacementHogNarrowBox) {
    const ui_text::FittedPair pair = ui_text::fitTextPair(
        "Ford 4.0L SOHC V6 (2007 Mustang)",
        "27.0 L -- 1649 CI",
        24.0f,
        240.0f,
        linearMeasure,
        12.0f);

    const float leftW = linearMeasure(pair.left.text, pair.left.height);
    const float rightW = linearMeasure(pair.right.text, pair.right.height);
    EXPECT_GT(pair.left.text.size(), 3u);
    EXPECT_EQ(pair.right.text, "27.0 L -- 1649 CI");
    EXPECT_LE(leftW + rightW, 240.0f + 1e-2f);
    EXPECT_LT(leftW + rightW, 240.0f);
}
