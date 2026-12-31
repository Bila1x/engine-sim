#include "../include/oscilloscope.h"

#include "../include/geometry_generator.h"
#include "../include/engine_sim_application.h"
#include "../include/ui_utilities.h"

Oscilloscope::Oscilloscope() {
    m_trace = nullptr;
    m_lineWidth = 1;
    m_drawReverse = true;
    m_checkMouse = true;
    m_drawZero = true;

    i_color = ysMath::Constants::One;
}

Oscilloscope::~Oscilloscope() {
    /* void */
}

void Oscilloscope::initialize(EngineSimApplication *app) {
    UiElement::initialize(app);

    i_color = m_app->getRed();
}

void Oscilloscope::update(float dt) {
    UiElement::update(dt);

    m_mouseBounds = m_bounds;
}

void Oscilloscope::render() {
    render(m_bounds);
}

void Oscilloscope::render(const Bounds &bounds) {
    const int n = m_trace->size();
    m_renderBuffer.resize(n);
    for (int i = 0; i < n; ++i) {
        m_renderBuffer[i] = dataPointToRenderPosition((*m_trace)[i], bounds);
    }

    GeometryGenerator::GeometryIndices lines;
    GeometryGenerator::PathParameters params;
    params.p0 = m_renderBuffer.data();
    params.p1 = nullptr;
    params.n0 = n;
    params.n1 = 0;

    m_app->getGeometryGenerator()->startShape();

    params.i = 0;
    params.width = pixelsToUnits(0.5f) * (float)m_lineWidth;
    if (!m_app->getGeometryGenerator()->startPath(params)) {
        return;
    }

    Point prev = (n > 0) ? m_renderBuffer[0] : Point();
    bool lastDetached = false;
    for (int i = 1; i < n; ++i) {
        const float s = (float)(i) / n;
        const Point p_i = m_renderBuffer[i];
        params.i = i;
        params.width = (float)m_lineWidth * std::fmaxf(
            pixelsToUnits(1.0f) * s,
            pixelsToUnits(0.5f));

        if (s > 0.95f) {
            params.width += pixelsToUnits(((s - 0.95f) / 0.05f) * 2);
        }

        const bool detached =
            prev.x > p_i.x
            || std::abs(p_i.x - prev.x) > pixelsToUnits(100.0f);
        m_app->getGeometryGenerator()->generatePathSegment(
            params,
            (detached || lastDetached) && !m_drawReverse);

        lastDetached = detached;

        prev = p_i;
    }

    m_app->getGeometryGenerator()->endShape(&lines);

    resetShader();

    if (m_drawZero) {
        GeometryGenerator::GeometryIndices zeroLine;
        const Point zeroA = dataPointToRenderPosition({ (float)m_trace->xMin, 0.0f }, bounds);
        const Point zeroB = dataPointToRenderPosition({ (float)m_trace->xMax, 0.0f }, bounds);

        GeometryGenerator::Line2dParameters params;
        params.x0 = zeroA.x;
        params.x1 = zeroB.x;
        params.y0 = zeroA.y;
        params.y1 = zeroB.y;
        params.lineWidth = pixelsToUnits(0.5f);

        m_app->getGeometryGenerator()->startShape();
        m_app->getGeometryGenerator()->generateLine2d(params);
        m_app->getGeometryGenerator()->endShape(&zeroLine);

        m_app->getShaders()->SetBaseColor(mix(m_app->getForegroundColor(), m_app->getBackgroundColor(), 0.95f));
        m_app->drawGenerated(zeroLine, 0x11, m_app->getShaders()->GetUiFlags());
    }

    m_app->getShaders()->SetBaseColor(i_color);
    m_app->drawGenerated(lines, 0x11, m_app->getShaders()->GetUiFlags());
}

Point Oscilloscope::dataPointToRenderPosition(
    const ScopeTrace::Point &p,
    const Bounds &bounds) const
{
    const float width = bounds.width();
    const float height = bounds.height();

    const float s_x = (float)((p.x - m_trace->xMin) / (m_trace->xMax - m_trace->xMin));
    const float s_y = (float)((p.y - m_trace->yMin) / (m_trace->yMax - m_trace->yMin));

    const Point local = { s_x * width, s_y * height };

    return getRenderPoint(bounds.getPosition(Bounds::bl) + local);
}
