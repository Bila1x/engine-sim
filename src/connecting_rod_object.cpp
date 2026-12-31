#include "../include/connecting_rod_object.h"

#include "../include/engine_sim_application.h"
#include "../include/units.h"
#include "../include/ui_utilities.h"

ConnectingRodObject::ConnectingRodObject() {
    m_cylinder = 0;
}

ConnectingRodObject::~ConnectingRodObject() {
    /* void */
}

void ConnectingRodObject::generateGeometry() {
    GeometryGenerator *gen = m_app->getGeometryGenerator();
    const EngineDescription::Cylinder &rod = getEngineDescription().cylinders[m_cylinder];

    GeometryGenerator::Line2dParameters params;
    params.x0 = params.x1 = 0;
    params.y0 = (float)(rod.bigEndLocal + rod.crankThrow * 0.6);
    params.y1 = (float)rod.littleEndLocal;
    params.lineWidth = (float)(rod.crankThrow * 0.5);

    gen->startShape();
    gen->generateLine2d(params);

    if (!rod.rodJournals.empty()) {
        GeometryGenerator::Circle2dParameters circleParams;
        circleParams.radius = static_cast<float>(rod.slaveThrow) * 1.5f;
        circleParams.center_x = 0.0f;
        circleParams.center_y = static_cast<float>(rod.bigEndLocal);

        gen->generateCircle2d(circleParams);
    }

    gen->endShape(&m_connectingRodBody);

    if (!rod.rodJournals.empty()) {
        gen->startShape();

        GeometryGenerator::Circle2dParameters circleParams;
        circleParams.radius = static_cast<float>(rod.crankThrow) * 0.2f;
        for (const EngineDescription::Position &journal : rod.rodJournals) {
            circleParams.center_x = static_cast<float>(journal.x);
            circleParams.center_y = static_cast<float>(journal.y);

            gen->generateCircle2d(circleParams);
        }

        gen->endShape(&m_pins);
    }
}

void ConnectingRodObject::render(const ViewParameters *view) {
    const EngineDescription::Cylinder &rod = getEngineDescription().cylinders[m_cylinder];
    const SimulationSnapshot::Body &body = getSnapshot().cylinders[m_cylinder].connectingRod;
    if (view->Sublayer != (rod.rodJournals.empty() ? 0 : 1)) return;

    const int layer = rod.layer;
    if (layer > view->Layer1 || layer < view->Layer0) return;

    const ysVector grey0 = mix(m_app->getBackgroundColor(), m_app->getForegroundColor(), 0.9333f);
    const ysVector grey1 = mix(m_app->getBackgroundColor(), m_app->getForegroundColor(), 0.8667f);
    const ysVector grey2 = mix(m_app->getBackgroundColor(), m_app->getForegroundColor(), 0.05f);

    ysVector color =
        (rod.bank % 2 == 0)
        ? grey0
        : grey1;
    color = tintByLayer(color, layer - view->Layer0);

    resetShader();
    setTransform(
        body,
        (float)rod.crankThrow,
        0.0f,
        (float)rod.bigEndLocal);

    m_app->getShaders()->SetBaseColor(color);
    m_app->getEngine()->DrawModel(
        m_app->getShaders()->GetRegularFlags(),
        m_app->getAssetManager()->GetModelAsset("ConnectingRod"),
        0x32 - layer);

    m_app->getShaders()->SetBaseColor(color);
    setTransform(body);
    m_app->drawGenerated(m_connectingRodBody, 0x32 - layer);

    if (!rod.rodJournals.empty()) {
        const ysVector shadow =
            tintByLayer(grey2, layer - view->Layer0);

        m_app->getShaders()->SetBaseColor(shadow);
        m_app->drawGenerated(m_pins, 0x32 - layer);
    }
}

void ConnectingRodObject::process(float dt) {
    /* void */
}

void ConnectingRodObject::destroy() {
    /* void */
}
