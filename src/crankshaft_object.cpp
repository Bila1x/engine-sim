#include "../include/crankshaft_object.h"

#include "../include/engine_sim_application.h"
#include "../include/ui_utilities.h"

CrankshaftObject::CrankshaftObject() {
    m_crankshaft = 0;
}

CrankshaftObject::~CrankshaftObject() {
    /* void */
}

void CrankshaftObject::generateGeometry() {
    /* void */
}

void CrankshaftObject::render(const ViewParameters *view) {
    if (view->Sublayer != 2) return;

    const ysVector grey0 = mix(m_app->getBackgroundColor(), m_app->getForegroundColor(), 0.7f);
    const ysVector grey1 = mix(m_app->getBackgroundColor(), m_app->getForegroundColor(), 0.6f);
    const ysVector grey2 = mix(m_app->getBackgroundColor(), m_app->getForegroundColor(), 0.2f);

    const EngineDescription::Crankshaft &crankshaft = getEngineDescription().crankshafts[m_crankshaft];
    const SimulationSnapshot::Body &body = getSnapshot().crankshafts[m_crankshaft];
    const int journalCount = static_cast<int>(crankshaft.rodJournalAngles.size());
    for (int i = 0; i < journalCount; ++i) {
        const int layer = i;
        if (layer > view->Layer1 || layer < view->Layer0) continue;

        const ysVector col = tintByLayer(grey0, layer - view->Layer0);

        resetShader();
        setTransform(
            body,
            (float)crankshaft.crankThrow,
            0.0f,
            0.0f,
            (float)crankshaft.rodJournalAngles[i]);

        m_app->getShaders()->SetBaseColor(col);
        m_app->getEngine()->DrawModel(
            m_app->getShaders()->GetRegularFlags(),
            m_app->getAssetManager()->GetModelAsset("Crankshaft"),
            0x32 - layer);
    }

    setTransform(
        body,
        (float)crankshaft.crankThrow,
        0.0f,
        0.0f,
        0.0f);
    m_app->getShaders()->SetBaseColor(grey1);
    m_app->getEngine()->DrawModel(
        m_app->getShaders()->GetRegularFlags(),
        m_app->getAssetManager()->GetModelAsset("CrankSnout"),
        0x32);

    m_app->getShaders()->SetBaseColor(grey2);
    m_app->getEngine()->DrawModel(
        m_app->getShaders()->GetRegularFlags(),
        m_app->getAssetManager()->GetModelAsset("CrankSnoutThreads"),
        0x32);
}

void CrankshaftObject::process(float dt) {
    /* void */
}

void CrankshaftObject::destroy() {
    /* void */
}
