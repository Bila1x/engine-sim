#include "../include/car_list_view.h"

#include "../include/engine_sim_application.h"
#include "../include/ui_utilities.h"

#include <algorithm>

#undef min
#undef max

CarListView::CarListView() {
    m_carList = nullptr;
}

CarListView::~CarListView() {
    /* void */
}

void CarListView::render() {
    constexpr float Margin = 10.0f;
    constexpr float RowHeight = 20.0f;
    constexpr float TextHeight = 18.0f;

    const std::vector<CarList::Car> &cars = m_carList->getCars();
    const int count = static_cast<int>(cars.size());

    // The rows, and a line above and below them
    const Bounds area = m_bounds.inset(Margin);
    const float height = std::fmin(area.height(), (count + 4) * RowHeight);
    const Bounds panel(
        std::fmin(area.width(), 600.0f), height, area.getPosition(Bounds::center), Bounds::center);
    drawFrame(panel, 1.0f, m_app->getForegroundColor(), m_app->getBackgroundColor());

    const int lines = std::max(3, static_cast<int>((height - RowHeight) / RowHeight));
    Grid grid;
    grid.h_cells = 1;
    grid.v_cells = lines;
    const Bounds body = panel.inset(Margin);

    drawAlignedText(
        count > 0 ? "CHOOSE A CAR" : "NO CARS FOUND",
        grid.get(body, 0, 0), TextHeight, Bounds::lm, Bounds::lm);

    // Scroll if they don't all fit
    const int rows = std::min(count, lines - 2);
    const int first = std::max(0, std::min(m_carList->getSelection() - rows / 2, count - rows));
    for (int i = 0; i < rows; ++i) {
        const Bounds row = grid.get(body, 0, i + 1);
        if (first + i == m_carList->getSelection()) {
            drawFrame(
                row,
                1.0f,
                m_app->getForegroundColor(),
                mix(m_app->getBackgroundColor(), m_app->getForegroundColor(), 0.1f));
        }

        const Bounds rowInner = row.inset(2.0f);
        const ui_text::FittedText fittedCar = fitText(
            cars[first + i].name, rowInner, TextHeight, 11.0f);
        drawAlignedText(
            fittedCar.text, rowInner, fittedCar.height, Bounds::lm, Bounds::lm);
    }

    const std::string status = m_carList->isLoading()
        ? "LOADING..."
        : "UP/DOWN: MOVE   ENTER: LOAD   ESCAPE: CLOSE";
    drawAlignedText(
        m_carList->getError().empty() ? status : m_carList->getError(),
        grid.get(body, 0, lines - 1), TextHeight, Bounds::lm, Bounds::lm);
}
