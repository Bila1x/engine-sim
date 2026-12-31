#include "../include/cylinder_bank_object.h"

#include "../include/engine_sim_application.h"

CylinderBankObject::CylinderBankObject() {
    m_bank = 0;
}

CylinderBankObject::~CylinderBankObject() {
    /* void */
}

void CylinderBankObject::generateGeometry() {
    const CylinderBank &bank = getEngineDescription().banks[m_bank].geometry;
    const double chamberHeight = getEngineDescription().banks[m_bank].chamberHeight;

    GeometryGenerator *gen = m_app->getGeometryGenerator();

    const float displayDepth = 1.0f - static_cast<float>(bank.getDisplayDepth());
    const float lineWidth = (float)(bank.getBore() * 0.1);
    const float margin = lineWidth * 0.25f;
    const float dx = -(float)(bank.getDy() * (margin + bank.getBore() / 2 + lineWidth / 2));
    const float dy = (float)(bank.getDx() * (margin + bank.getBore() / 2 + lineWidth / 2));
    const float top_x =
        (float)(bank.getX() + bank.getDx() * (bank.getDeckHeight() + chamberHeight));
    const float top_y =
        (float)(bank.getY() + bank.getDy() * (bank.getDeckHeight() + chamberHeight));
    const float bottom_x =
        (float)(bank.getX() + bank.getDx() * (displayDepth * bank.getDeckHeight()));
    const float bottom_y =
        (float)(bank.getY() + bank.getDy() * (displayDepth * bank.getDeckHeight()));

    GeometryGenerator::Line2dParameters params;
    params.lineWidth = lineWidth;

    GeometryGenerator::Circle2dParameters circleParams;
    circleParams.radius = lineWidth / 2.0f;
    circleParams.maxEdgeLength = m_app->pixelsToUnits(5.0f);

    gen->startShape();

    params.x0 = top_x + dx;
    params.y0 = top_y + dy;
    params.x1 = bottom_x + dx;
    params.y1 = bottom_y + dy;
    gen->generateLine2d(params);

    circleParams.center_x = params.x1;
    circleParams.center_y = params.y1;
    gen->generateCircle2d(circleParams);

    params.x0 = top_x - dx;
    params.y0 = top_y - dy;
    params.x1 = bottom_x - dx;
    params.y1 = bottom_y - dy;
    gen->generateLine2d(params);

    circleParams.center_x = params.x1;
    circleParams.center_y = params.y1;
    gen->generateCircle2d(circleParams);

    gen->endShape(&m_walls);
}

void CylinderBankObject::render(const ViewParameters *view) {
    if (view->Sublayer != 0) return;

    resetShader();

    const ysVector col = ysMath::Add(
        ysMath::Mul(m_app->getForegroundColor(), ysMath::LoadScalar(0.01f)),
        ysMath::Mul(m_app->getBackgroundColor(), ysMath::LoadScalar(0.99f))
    );

    m_app->getShaders()->SetBaseColor(m_app->getPink());
    m_app->drawGenerated(m_walls, 0x0);
}

void CylinderBankObject::process(float dt) {
    /* void */
}

void CylinderBankObject::destroy() {
    /* void */
}
