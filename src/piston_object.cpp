#include "../include/piston_object.h"

#include "../include/engine_sim_application.h"

PistonObject::PistonObject() {
    m_cylinder = 0;
    m_wristPinHole = {};
}

PistonObject::~PistonObject() {
    /* void */
}

void PistonObject::generateGeometry() {
    GeometryGenerator *gen = m_app->getGeometryGenerator();
    const EngineDescription::Cylinder &cylinder = getEngineDescription().cylinders[m_cylinder];
    const double bore = getEngineDescription().banks[cylinder.bank].geometry.getBore();

    GeometryGenerator::Circle2dParameters circleParams;
    circleParams.center_x = 0.0f;
    circleParams.center_y = (float)cylinder.wristPinLocation;
    circleParams.maxEdgeLength = m_app->pixelsToUnits(5.0f);
    circleParams.radius = (float)(bore / 10) * 0.75f;
    gen->startShape();
    gen->generateCircle2d(circleParams);
    gen->endShape(&m_wristPinHole);
}

void PistonObject::render(const ViewParameters *view) {
    const EngineDescription::Cylinder &cylinder = getEngineDescription().cylinders[m_cylinder];
    const SimulationSnapshot::Body &body = getSnapshot().cylinders[m_cylinder].piston;
    const int layer = cylinder.layer;
    if (layer > view->Layer1 || layer < view->Layer0) return;

    const ysVector col = tintByLayer(m_app->getForegroundColor(), layer - view->Layer0);
    const ysVector holeCol = tintByLayer(m_app->getBackgroundColor(), layer - view->Layer0);

    resetShader();
    setTransform(
        body,
        (float)(getEngineDescription().banks[cylinder.bank].geometry.getBore() / 2),
        0.0f,
        (float)(-cylinder.compressionHeight - cylinder.wristPinLocation));

    m_app->getShaders()->SetBaseColor(col);
    m_app->getEngine()->DrawModel(
        m_app->getShaders()->GetRegularFlags(),
        m_app->getAssetManager()->GetModelAsset("Piston"),
        0x32 - layer);

    setTransform(body);
    m_app->getShaders()->SetBaseColor(holeCol);
    m_app->drawGenerated(m_wristPinHole, 0x32 - layer);
}

void PistonObject::process(float dt) {
    /* void */
}

void PistonObject::destroy() {
    /* void */
}
