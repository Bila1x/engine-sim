#include "../include/combustion_chamber_object.h"

#include "../include/engine_sim_application.h"

CombustionChamberObject::CombustionChamberObject() {
    m_cylinder = 0;
}

CombustionChamberObject::~CombustionChamberObject() {
    /* void */
}

void CombustionChamberObject::generateGeometry() {
    GeometryGenerator *gen = m_app->getGeometryGenerator();
    const SimulationSnapshot::Cylinder &cylinder = getSnapshot().cylinders[m_cylinder];
    const EngineDescription &engine = getEngineDescription();
    const EngineDescription::Bank &bank = engine.banks[engine.cylinders[m_cylinder].bank];

    const float lineWidth = (float)cylinder.flameTravelX * 2;
    double flameTop_x, flameTop_y;
    double flameBottom_x, flameBottom_y;

    bank.geometry.getPositionAboveDeck(bank.chamberHeight, &flameTop_x, &flameTop_y);
    bank.geometry.getPositionAboveDeck(bank.chamberHeight - cylinder.flameTravelY, &flameBottom_x, &flameBottom_y);

    GeometryGenerator::Line2dParameters params;
    params.lineWidth = lineWidth;

    gen->startShape();

    params.x0 = (float)flameTop_x;
    params.y0 = (float)flameTop_y;
    params.x1 = (float)flameBottom_x;
    params.y1 = (float)flameBottom_y;
    gen->generateLine2d(params);

    gen->endShape(&m_indices);
}

void CombustionChamberObject::render(const ViewParameters *view) {
    resetShader();

    const int bank = getEngineDescription().cylinders[m_cylinder].bank;
    if (m_cylinder == getEngineDescription().foremostCylinder(bank, view->Layer0)) {
        if (getSnapshot().cylinders[m_cylinder].lit) {
            m_app->getShaders()->SetBaseColor(
                ysMath::Mul(
                    m_app->getOrange(),
                    ysMath::LoadVector(1.0f, 1.0f, 1.0f, 0.6f)));
            m_app->drawGenerated(m_indices, 0x35);
        }
    }
}

void CombustionChamberObject::process(float dt) {
    /* void */
}

void CombustionChamberObject::destroy() {
    /* void */
}
