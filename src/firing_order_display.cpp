#include "../include/firing_order_display.h"

#include "../include/units.h"
#include "../include/gauge.h"
#include "../include/constants.h"
#include "../include/engine_sim_application.h"
#include "../include/ui_utilities.h"

#include <sstream>

#undef min

FiringOrderDisplay::FiringOrderDisplay() {
    /* void */
}

FiringOrderDisplay::~FiringOrderDisplay() {
    /* void */
}

void FiringOrderDisplay::initialize(EngineSimApplication *app) {
    UiElement::initialize(app);
}

void FiringOrderDisplay::destroy() {
    UiElement::destroy();
}

void FiringOrderDisplay::update(float dt) {
    UiElement::update(dt);

    const std::vector<SimulationSnapshot::Cylinder> &cylinders = getSnapshot().cylinders;
    m_cylinderLit.resize(cylinders.size(), 0.0f);

    for (size_t i = 0; i < cylinders.size(); ++i) {
        if (cylinders[i].litSinceLastSnapshot) {
            m_cylinderLit[i] = 0.05f + 0.95f * m_cylinderLit[i];
        }
        else {
            m_cylinderLit[i] *= (dt / (dt + 0.01f));
        }
    }
}

void FiringOrderDisplay::render() {
    drawFrame(m_bounds, 1.0, m_app->getForegroundColor(), m_app->getBackgroundColor());

    const Bounds title = m_bounds.verticalSplit(1.0f, 0.9f);
    const Bounds body = m_bounds.verticalSplit(0.0f, 0.9f);

    const float pad = std::fmin(
        20.0f,
        std::fmin(m_bounds.width(), m_bounds.height()) * 0.1f);
    drawCenteredText(
        "Ignition",
        title.inset(pad),
        std::fmin(24.0f, m_bounds.height() * 0.055f));

    const EngineDescription &engine = *getSnapshot().engine;
    const int banks = static_cast<int>(engine.banks.size());

    Grid grid;
    grid.h_cells = banks;
    grid.v_cells = 1;

    GeometryGenerator *generator = m_app->getGeometryGenerator();

    const ysVector background = m_app->getBackgroundColor();
    const ysVector hot = mix(background, m_app->getForegroundColor(), 1.0f);
    const ysVector fixed = mix(background, m_app->getForegroundColor(), 0.02f);
    const ysVector cold = mix(background, m_app->getForegroundColor(), 0.001f);

    std::vector<int> orderedBanks;
    std::vector<int> bankToIndex(banks);
    for (int i = 0; i < banks; ++i) {
        orderedBanks.push_back(i);
    }

    std::sort(
        orderedBanks.begin(),
        orderedBanks.end(),
        [&engine](int a, int b) {
            return engine.banks[a].geometry.getAngle() < engine.banks[b].geometry.getAngle();
        });
    for (int i = 0; i < banks; ++i) {
        bankToIndex[orderedBanks[i]] = i;
    }

    for (size_t i = 0; i < engine.cylinders.size(); ++i) {
        const EngineDescription::Cylinder &cylinder = engine.cylinders[i];
        const int cylindersInBank = engine.banks[cylinder.bank].geometry.getCylinderCount();
        const int bankIndex = bankToIndex[cylinder.bank];
        const double lit = m_cylinderLit[i];

        const Bounds &b = grid.get(body, banks - bankIndex - 1, 0);

        Grid bankGrid = { 1, cylindersInBank };
        const Bounds &b_cyl =
            bankGrid.get(
                b,
                0,
                cylindersInBank - cylinder.indexInBank - 1).inset(5.0f);

        const Bounds worldBounds = getRenderBounds(b_cyl);
        const Point position = worldBounds.getPosition(Bounds::center);

        const float radius = std::min(worldBounds.height() / 2, worldBounds.width() / 2);

        GeometryGenerator::Circle2dParameters params;
        params.center_x = position.x;
        params.center_y = position.y;
        params.radius = radius * 0.75f;
        params.maxEdgeLength = pixelsToUnits(5.0f);

        GeometryGenerator::Ring2dParameters ringParams;
        ringParams.center_x = position.x;
        ringParams.center_y = position.y;
        ringParams.innerRadius = radius * 0.8f;
        ringParams.outerRadius = radius * 0.85f;
        ringParams.maxEdgeLength = pixelsToUnits(5.0f);

        GeometryGenerator::GeometryIndices ring, light;
        generator->startShape();
        generator->generateRing2d(ringParams);
        generator->endShape(&ring);

        generator->startShape();
        generator->generateCircle2d(params);
        generator->endShape(&light);

        m_app->getShaders()->SetBaseColor(fixed);
        m_app->drawGenerated(ring, 0x11, m_app->getShaders()->GetUiFlags());

        m_app->getShaders()->SetBaseColor(mix(cold, hot, (float)lit));
        m_app->drawGenerated(light, 0x11, m_app->getShaders()->GetUiFlags());
    }

    UiElement::render();
}
