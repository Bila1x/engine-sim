#include "../include/info_cluster.h"

#include "../include/engine_sim_application.h"

#include <sstream>
#include <iomanip>

InfoCluster::InfoCluster() {
    m_engine = nullptr;
    m_logMessage = "Started";
}

InfoCluster::~InfoCluster() {
    /* void */
}

void InfoCluster::initialize(EngineSimApplication *app) {
    UiElement::initialize(app);
}

void InfoCluster::destroy() {
    UiElement::destroy();
}

void InfoCluster::update(float dt) {
    UiElement::update(dt);
}

void InfoCluster::render() {
    Grid grid;
    grid.h_cells = 6;
    grid.v_cells = 4;

    const Bounds logoBounds = grid.get(m_bounds, 0, 0, 1, 2);
    drawFrame(logoBounds, 1.0f, m_app->getForegroundColor(), m_app->getBackgroundColor());

    drawModel(
        m_app->getAssetManager()->GetModelAsset("Logo"),
        m_app->getForegroundColor(),
        logoBounds.getPosition(Bounds::center),
        Point(logoBounds.height(), logoBounds.height()) * 0.75f);

    const Bounds titleBounds = grid.get(m_bounds, 1, 0, 5, 2);
    drawFrame(titleBounds, 1.0f, m_app->getForegroundColor(), m_app->getBackgroundColor());

    Grid titleSplit;
    titleSplit.h_cells = 1;
    titleSplit.v_cells = 3;
    const float titleScale = std::fmin(1.0f, titleBounds.height() / 120.0f);
    const float titlePad = 10.0f * titleScale;
    drawAlignedText(
        "ENGINE SIMULATOR",
        titleSplit.get(titleBounds, 0, 0).inset(titlePad).move({ 0.0f, -21.0f * titleScale }),
        42.0f * titleScale,
        Bounds::bl,
        Bounds::bl);
    drawAlignedText(
        "YOUTUBE/ANGETHEGREAT",
        titleSplit.get(titleBounds, 0, 1).inset(titlePad).move({ 0.0f, 5.0f * titleScale }),
        24.0f * titleScale,
        Bounds::tl,
        Bounds::tl);
    drawAlignedText(
        "BUILD: v" + EngineSimApplication::getBuildVersion() + " // " __DATE__,
        titleSplit.get(titleBounds, 0, 2).inset(titlePad).move({ 0.0f, 10.0f * titleScale }),
        16.0f * titleScale,
        Bounds::tl,
        Bounds::tl);

    const Bounds engineInfoBounds = grid.get(m_bounds, 0, 2, 6, 1);
    drawFrame(engineInfoBounds, 1.0f, m_app->getForegroundColor(), m_app->getBackgroundColor());

    const float infoPad = std::fmin(10.0f, engineInfoBounds.height() * 0.18f);
    const Bounds engineInfoInner = engineInfoBounds.inset(infoPad);
    const float infoTargetHeight = std::fmin(24.0f, engineInfoInner.height());
    const std::string engineName = (m_engine != nullptr) ? m_engine->getName() : "<NO ENGINE>";

    std::stringstream ss;
    if (m_engine != nullptr) {
        ss << std::fixed;

        if (m_engine->getDisplacement() < units::volume(1.0, units::L)) {
            ss << std::setprecision(0) << units::convert(m_engine->getDisplacement(), units::cc) << " cc -- ";
        }
        else {
            ss << std::setprecision(1) << units::convert(m_engine->getDisplacement(), units::L) << " L -- ";
        }

        ss << std::setprecision(0) << units::convert(m_engine->getDisplacement(), units::cubic_inches) << " CI";
    }
    else {
        ss << "N/A";
    }

    const ui_text::FittedPair engineRow = fitTextPair(
        engineName,
        ss.str(),
        engineInfoInner,
        infoTargetHeight,
        std::fmin(12.0f, infoTargetHeight));

    drawAlignedText(
        engineRow.left.text,
        engineInfoInner,
        engineRow.left.height,
        Bounds::lm,
        Bounds::lm);

    drawAlignedText(
        engineRow.right.text,
        engineInfoInner,
        engineRow.right.height,
        Bounds::rm,
        Bounds::rm);

    const Bounds infoMessagesBounds = grid.get(m_bounds, 0, 3, 6, 1);
    drawFrame(infoMessagesBounds, 1.0f, m_app->getForegroundColor(), m_app->getBackgroundColor());

    const float msgPad = std::fmin(10.0f, infoMessagesBounds.height() * 0.18f);
    const Bounds infoMessagesInner = infoMessagesBounds.inset(msgPad);
    const float msgTargetHeight = std::fmin(24.0f, infoMessagesInner.height());
    const ui_text::FittedText fittedMessage = fitText(
        m_logMessage,
        infoMessagesInner,
        msgTargetHeight,
        std::fmin(12.0f, msgTargetHeight));

    drawAlignedText(
        fittedMessage.text,
        infoMessagesInner,
        fittedMessage.height,
        Bounds::lm,
        Bounds::lm);
}
