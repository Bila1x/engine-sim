#include "../include/options_menu_view.h"

#include "../include/engine_sim_application.h"
#include "../include/ui_utilities.h"

#include <algorithm>
#include <cmath>
#include <string>

#undef min
#undef max

OptionsMenuView::OptionsMenuView() {
    m_optionsMenu = nullptr;
}

OptionsMenuView::~OptionsMenuView() {
    /* void */
}

void OptionsMenuView::render() {
    if (m_optionsMenu == nullptr) return;

    constexpr float Margin = 10.0f;
    constexpr float RowHeight = 20.0f;
    constexpr float TextHeight = 18.0f;

    const int count = static_cast<int>(OptionsMenu::Item::Count);

    // The rows, and a line above and below them
    const Bounds area = m_bounds.inset(Margin);
    const float height = std::fmin(area.height(), (count + 4) * RowHeight);
    const Bounds panel(
        std::fmin(area.width(), 600.0f), height, area.getPosition(Bounds::center), Bounds::center);
    drawFrame(panel, 1.0f, m_app->getForegroundColor(), m_app->getBackgroundColor());

    const int lines = std::max(count + 2, static_cast<int>((height - RowHeight) / RowHeight));
    Grid grid;
    grid.h_cells = 1;
    grid.v_cells = lines;
    const Bounds body = panel.inset(Margin);

    const float textHeight = std::fmin(TextHeight, grid.get(body, 0, 0).height());
    const float minTextHeight = std::fmin(11.0f, textHeight);

    const Bounds titleRow = grid.get(body, 0, 0);
    const ui_text::FittedText fittedTitle = fitText(
        "OPTIONS", titleRow, textHeight, minTextHeight);
    drawAlignedText(
        fittedTitle.text, titleRow, fittedTitle.height, Bounds::lm, Bounds::lm);

    const int volumePercent = static_cast<int>(
        std::lround(m_optionsMenu->getGearWhineVolume() * 100.0f));
    const std::string volumeValue = std::to_string(volumePercent) + "%" +
        (m_optionsMenu->isGearWhineEnabled() ? "" : " (OFF)");

    const std::string labels[2] = {
        "GEAR WHINE",
        "GEAR WHINE VOLUME"
    };
    const std::string values[2] = {
        m_optionsMenu->isGearWhineEnabled() ? "ON" : "OFF",
        volumeValue
    };

    for (int i = 0; i < count; ++i) {
        const Bounds row = grid.get(body, 0, i + 1);
        if (i == m_optionsMenu->getSelection()) {
            drawFrame(
                row,
                1.0f,
                m_app->getForegroundColor(),
                mix(m_app->getBackgroundColor(), m_app->getForegroundColor(), 0.1f));
        }

        const Bounds rowInner = row.inset(2.0f);
        const ui_text::FittedPair fittedRow = fitTextPair(
            labels[i], values[i], rowInner, textHeight, minTextHeight);
        drawAlignedText(
            fittedRow.left.text, rowInner, fittedRow.left.height, Bounds::lm, Bounds::lm);
        drawAlignedText(
            fittedRow.right.text, rowInner, fittedRow.right.height, Bounds::rm, Bounds::rm);
    }

    const Bounds hintRow = grid.get(body, 0, lines - 1);
    const ui_text::FittedText fittedHint = fitText(
        "UP/DOWN: MOVE   LEFT/RIGHT: ADJUST   ESC/O: CLOSE",
        hintRow,
        textHeight,
        minTextHeight);
    drawAlignedText(
        fittedHint.text, hintRow, fittedHint.height, Bounds::lm, Bounds::lm);
}
