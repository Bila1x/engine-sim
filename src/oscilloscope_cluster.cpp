#include "../include/oscilloscope_cluster.h"

#include "../include/engine_sim_application.h"

#include <sstream>

OscilloscopeCluster::OscilloscopeCluster() {
    m_torqueScope = nullptr;
    m_powerScope = nullptr;
    m_totalExhaustFlowScope = nullptr;
    m_intakeFlowScope = nullptr;
    m_exhaustFlowScope = nullptr;
    m_exhaustValveLiftScope = nullptr;
    m_intakeValveLiftScope = nullptr;
    m_audioWaveformScope = nullptr;
    m_cylinderPressureScope = nullptr;
    m_sparkAdvanceScope = nullptr;
    m_cylinderMoleculesScope = nullptr;
    m_pvScope = nullptr;

    for (int i = 0; i < MaxLayeredScopes; ++i) {
        m_currentFocusScopes[i] = nullptr;
    }

    m_torque = 0;
    m_power = 0;

    m_updatePeriod = 0.25f;
    m_updateTimer = 0.0f;
}

OscilloscopeCluster::~OscilloscopeCluster() {
    /* void */
}

void OscilloscopeCluster::initialize(EngineSimApplication *app) {
    UiElement::initialize(app);

    m_torqueScope = addElement<Oscilloscope>(this);
    m_powerScope = addElement<Oscilloscope>(this);
    m_exhaustFlowScope = addElement<Oscilloscope>(this);
    m_totalExhaustFlowScope = addElement<Oscilloscope>(this);
    m_intakeFlowScope = addElement<Oscilloscope>(this);
    m_audioWaveformScope = addElement<Oscilloscope>(this);
    m_intakeValveLiftScope = addElement<Oscilloscope>(this);
    m_exhaustValveLiftScope = addElement<Oscilloscope>(this);
    m_cylinderPressureScope = addElement<Oscilloscope>(this);
    m_sparkAdvanceScope = addElement<Oscilloscope>(this);
    m_cylinderMoleculesScope = addElement<Oscilloscope>(this);
    m_pvScope = addElement<Oscilloscope>(this);

    // Torque
    m_torqueScope->m_lineWidth = 2.0f;
    m_torqueScope->m_drawReverse = false;
    m_torqueScope->i_color = m_app->getOrange();

    // Power
    m_powerScope->m_lineWidth = 2.0f;
    m_powerScope->m_drawReverse = false;
    m_powerScope->i_color = m_app->getPink();

    // Total exhaust flow
    m_totalExhaustFlowScope->m_lineWidth = 2.0f;
    m_totalExhaustFlowScope->m_drawReverse = false;
    m_totalExhaustFlowScope->i_color = m_app->getOrange();

    // Exhaust flow
    m_exhaustFlowScope->m_lineWidth = 2.0f;
    m_exhaustFlowScope->m_drawReverse = false;
    m_exhaustFlowScope->i_color = m_app->getOrange();

    // Intake flow
    m_intakeFlowScope->m_lineWidth = 2.0f;
    m_intakeFlowScope->m_drawReverse = false;
    m_intakeFlowScope->i_color = m_app->getBlue();

    // Cylinder molcules
    m_cylinderMoleculesScope->m_lineWidth = 4.0f;
    m_cylinderMoleculesScope->m_drawReverse = false;
    m_cylinderMoleculesScope->i_color = m_app->getForegroundColor();

    // Audio waveform scope
    m_audioWaveformScope->m_lineWidth = 2.0f;
    m_audioWaveformScope->m_drawReverse = false;
    m_audioWaveformScope->i_color = m_app->getBlue();

    // Valve lift scopes
    m_exhaustValveLiftScope->m_lineWidth = 2.0f;
    m_exhaustValveLiftScope->m_drawReverse = false;
    m_exhaustValveLiftScope->i_color = m_app->getOrange();

    m_intakeValveLiftScope->m_lineWidth = 2.0f;
    m_intakeValveLiftScope->m_drawReverse = false;
    m_intakeValveLiftScope->i_color = m_app->getBlue();

    // Cylinder pressure scope
    m_cylinderPressureScope->m_lineWidth = 2.0f;
    m_cylinderPressureScope->m_drawReverse = false;
    m_cylinderPressureScope->i_color = m_app->getOrange();

    // Pressure volume scope
    m_pvScope->m_lineWidth = 2.0f;
    m_pvScope->m_drawReverse = true;
    m_pvScope->i_color = m_app->getOrange();

    // Spark advance scope
    m_sparkAdvanceScope->m_lineWidth = 2.0f;
    m_sparkAdvanceScope->m_drawReverse = true;
    m_sparkAdvanceScope->i_color = m_app->getOrange();

    m_currentFocusScopes[0] = m_totalExhaustFlowScope;
    m_currentFocusScopes[1] = nullptr;

    const double maxRpm = units::toRpm(getSnapshot().engine->redline) + 500;
    m_torqueTrace = m_powerTrace = ScopeTrace(100, 0, maxRpm, 0, 0, true);
    m_sparkAdvanceTrace = ScopeTrace(
        1024, 0, units::rpm(10000), -units::angle(30, units::deg), units::angle(60, units::deg));

    m_torqueScope->m_trace = &m_torqueTrace;
    m_powerScope->m_trace = &m_powerTrace;
    m_sparkAdvanceScope->m_trace = &m_sparkAdvanceTrace;

    m_torqueUnits = app->getAppSettings()->torqueUnits;
    m_powerUnits = app->getAppSettings()->powerUnits;
}

void OscilloscopeCluster::destroy() {
    UiElement::destroy();
}

void OscilloscopeCluster::signal(UiElement *element, Event event) {
    if (event == Event::Clicked) {
        if (element == m_audioWaveformScope) {
            m_currentFocusScopes[0] = m_audioWaveformScope;
            m_currentFocusScopes[1] = nullptr;
        }
        else if (element == m_powerScope || element == m_torqueScope) {
            m_currentFocusScopes[0] = m_torqueScope;
            m_currentFocusScopes[1] = m_powerScope;
            m_currentFocusScopes[2] = nullptr;
        }
        else if (element == m_totalExhaustFlowScope) {
            m_currentFocusScopes[0] = m_totalExhaustFlowScope;
            m_currentFocusScopes[1] = nullptr;
        }
        else if (
            element == m_intakeValveLiftScope
            || element == m_exhaustValveLiftScope)
        {
            m_currentFocusScopes[0] = m_intakeValveLiftScope;
            m_currentFocusScopes[1] = m_exhaustValveLiftScope;
            m_currentFocusScopes[2] = nullptr;
        }
        else if (element == m_pvScope) {
            m_currentFocusScopes[0] = m_pvScope;
            m_currentFocusScopes[1] = nullptr;
        }
        else if (
            element == m_intakeFlowScope
            || element == m_exhaustFlowScope
            || element == m_cylinderMoleculesScope)
        {
            m_currentFocusScopes[0] = m_intakeFlowScope;
            m_currentFocusScopes[1] = m_exhaustFlowScope;
            m_currentFocusScopes[2] = m_cylinderMoleculesScope;
            m_currentFocusScopes[3] = nullptr;
        }
        else if (element == m_cylinderPressureScope) {
            m_currentFocusScopes[0] = m_cylinderPressureScope;
            m_currentFocusScopes[1] = nullptr;
        }
        else if (element == m_sparkAdvanceScope) {
            m_currentFocusScopes[0] = m_sparkAdvanceScope;
            m_currentFocusScopes[1] = nullptr;
        }
    }
}

void OscilloscopeCluster::update(float dt) {
    const SimulationSnapshot &snapshot = getSnapshot();
    const double torque = (m_torqueUnits == "Nm")
        ? (units::convert(snapshot.dynoTorque, units::Nm))
        : (units::convert(snapshot.dynoTorque, units::ft_lb));

    const double power = (m_powerUnits == "kW")
        ? (units::convert(snapshot.dynoPower, units::kW))
        : (units::convert(snapshot.dynoPower, units::hp));

    m_torque = m_torque * 0.95 + 0.05 * torque;
    m_power = m_power * 0.95 + 0.05 * power;

    // Drawn over each other, so on the same scale
    ScopeTrace::shareRangeY(&m_torqueTrace, &m_powerTrace);
    m_torqueTrace.xMax = m_powerTrace.xMax =
        std::fmax(m_powerTrace.xMax, snapshot.telemetry.maxRpm);

    if (m_updateTimer <= 0 && snapshot.dynoEnabled) {
        m_updateTimer = m_updatePeriod;

        m_torqueTrace.add(snapshot.rpm, m_torque);
        m_powerTrace.add(snapshot.rpm, m_power);
    }

    m_sparkAdvanceTrace.add(-snapshot.crankshaftVelocity, snapshot.timingAdvance);

    m_updateTimer -= dt;

    UiElement::update(dt);
}

void OscilloscopeCluster::render() {
    const SimulationTelemetry &telemetry = getSnapshot().telemetry;
    m_totalExhaustFlowScope->m_trace = &telemetry.totalExhaustFlow;
    m_exhaustFlowScope->m_trace = &telemetry.exhaustFlow;
    m_intakeFlowScope->m_trace = &telemetry.intakeFlow;
    m_cylinderMoleculesScope->m_trace = &telemetry.cylinderMolecules;
    m_exhaustValveLiftScope->m_trace = &telemetry.exhaustValveLift;
    m_intakeValveLiftScope->m_trace = &telemetry.intakeValveLift;
    m_cylinderPressureScope->m_trace = &telemetry.cylinderPressure;
    m_pvScope->m_trace = &telemetry.pressureVolume;
    m_audioWaveformScope->m_trace = &telemetry.audioWaveform;

    Grid grid;
    grid.h_cells = 3;
    grid.v_cells = 4;

    const Bounds &hpTorqueBounds = grid.get(m_bounds, 0, 3);
    renderScope(m_torqueScope, hpTorqueBounds, "Torque/Power");
    renderScope(m_powerScope, hpTorqueBounds, "", true);

    const Bounds &valveLiftBounds = grid.get(m_bounds, 2, 2);
    renderScope(m_intakeValveLiftScope, valveLiftBounds, "Valve Lift");
    renderScope(m_exhaustValveLiftScope, valveLiftBounds, "", true);

    const Bounds &flowBounds = grid.get(m_bounds, 2, 3);
    renderScope(m_intakeFlowScope, flowBounds, "Flow");
    renderScope(m_exhaustFlowScope, flowBounds, "", true);
    renderScope(m_cylinderMoleculesScope, flowBounds, "", true);

    const Bounds &audioWaveformBounds = grid.get(m_bounds, 0, 2);
    renderScope(m_audioWaveformScope, audioWaveformBounds, "Waveform");

    const Bounds &cylinderPressureBounds = grid.get(m_bounds, 1, 3);
    renderScope(m_pvScope, cylinderPressureBounds, "pressure-volume");

    const Bounds &totalExhaustPressureBounds = grid.get(m_bounds, 1, 2);
    renderScope(m_totalExhaustFlowScope, totalExhaustPressureBounds, "Total Exhaust Flow");

    const Bounds &focusBounds = grid.get(m_bounds, 0, 0, 3, 2);
    Bounds focusTitle = focusBounds;
    focusTitle.m0.y = focusTitle.m1.y - (24.0f + 15.0f);
    Bounds focusBody = focusBounds;
    focusBody.m1 = focusBody.m1 - Point(0.0f, 24.0f + 15.0f);

    drawFrame(focusTitle, 1.0, m_app->getForegroundColor(), m_app->getBackgroundColor());
    drawFrame(focusBody, 1.0, m_app->getForegroundColor(), m_app->getBackgroundColor());

    for (int i = 0; i < MaxLayeredScopes; ++i) {
        if (m_currentFocusScopes[i] != nullptr) {
            m_currentFocusScopes[i]->render(focusBody);
        }
        else break;
    }

    UiElement::render();
}

void OscilloscopeCluster::renderScope(
    Oscilloscope *osc,
    const Bounds &bounds,
    const std::string &title,
    bool overlay)
{
    if (!overlay) {
        drawFrame(bounds, 1.0, m_app->getForegroundColor(), m_app->getBackgroundColor());
    }

    if (osc == m_currentFocusScopes[0]) {
        Grid grid;
        grid.h_cells = 3;
        grid.v_cells = 4;

        const Bounds &focusBounds = grid.get(m_bounds, 0, 0, 3, 2);
        Bounds focusTitle = focusBounds;
        focusTitle.m1 -= Point(0.0f, 24.0f + 15.0f);
        Bounds focusBody = focusBounds;
        focusTitle.m1 += Point(0.0f, 24.0f + 15.0f);

        const float pad = std::fmin(
            20.0f,
            std::fmin(focusTitle.width(), focusTitle.height()) * 0.08f);
        drawText(
            title,
            focusTitle.inset(pad),
            std::fmin(24.0f, focusTitle.height() * 0.14f),
            Bounds::tl);
    }

    osc->m_bounds = bounds;
}
