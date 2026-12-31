#include "../include/cylinder_pressure_gauge.h"

#include "../include/units.h"
#include "../include/gauge.h"
#include "../include/constants.h"
#include "../include/engine_sim_application.h"

#include <sstream>

CylinderPressureGauge::CylinderPressureGauge() {
    /* void */
}

CylinderPressureGauge::~CylinderPressureGauge() {
    /* void */
}

void CylinderPressureGauge::initialize(EngineSimApplication *app) {
    UiElement::initialize(app);
}

void CylinderPressureGauge::destroy() {
    UiElement::destroy();
}

void CylinderPressureGauge::update(float dt) {
    UiElement::update(dt);
}

void CylinderPressureGauge::render() {
    drawFrame(m_bounds, 1.0, m_app->getForegroundColor(), m_app->getBackgroundColor());

    const Bounds title = m_bounds.verticalSplit(1.0f, 0.9f);
    const Bounds body = m_bounds.verticalSplit(0.0f, 0.9f);

    drawCenteredText("Cyl. Press. [PSI]", title.inset(10.0f), 24.0f);

    const EngineDescription &engine = *getSnapshot().engine;
    const int banks = static_cast<int>(engine.banks.size());

    Grid grid;
    grid.h_cells = banks;
    grid.v_cells = 1;

    while (m_gauges.size() < engine.cylinders.size()) {
        m_gauges.push_back(addElement<Gauge>());
    }

    for (int i = 0; i < static_cast<int>(engine.cylinders.size()); ++i) {
        const EngineDescription::Cylinder &cylinder = engine.cylinders[i];
        const int cylindersInBank = engine.banks[cylinder.bank].geometry.getCylinderCount();

        const Bounds &b = grid.get(body, cylinder.bank, 0);

        Grid bankGrid = { 1, cylindersInBank };
        const Bounds &b_cyl =
            bankGrid.get(
                b,
                0,
                cylindersInBank - cylinder.indexInBank - 1).inset(5.0f);

        const double value = units::convert(getSnapshot().cylinders[i].pressure, units::psi);

        std::stringstream ss;
        ss << std::lround(value);
        drawCenteredText(ss.str(), b_cyl.verticalSplit(0.0f, 2 / 6.0f), b_cyl.height() / 6);

        m_gauges[i]->m_bounds = b_cyl;
        m_gauges[i]->setLocalPosition({ 0, 0 });
        m_gauges[i]->m_min = 0;
        m_gauges[i]->m_max = 1000;
        m_gauges[i]->m_minorStep = 20;
        m_gauges[i]->m_majorStep = 100;
        m_gauges[i]->m_maxMinorTick = 400;
        m_gauges[i]->m_thetaMin = (float)constants::pi * 1.2f;
        m_gauges[i]->m_thetaMax = -(float)constants::pi * 0.2f;
        m_gauges[i]->m_outerRadius = std::fmin(b_cyl.width(), b_cyl.height()) / 2.0f;
        m_gauges[i]->m_value = (float)value;
        m_gauges[i]->m_needleOuterRadius = m_gauges[i]->m_outerRadius * 0.7f;
        m_gauges[i]->m_needleInnerRadius = -m_gauges[i]->m_outerRadius * 0.1f;
        m_gauges[i]->m_needleWidth = 2.0;
        m_gauges[i]->m_gamma = 0.5f;
        m_gauges[i]->setBandCount(2);
        m_gauges[i]->setBand({ ysMath::Constants::One, 400, 1000, 3.0f }, 0);
        m_gauges[i]->setBand({ ysColor::srgbiToLinear(0x77CEE0), 0.0f, 14.6959f, 3.0f, 0.0f }, 1);
    }

    UiElement::render();
}
