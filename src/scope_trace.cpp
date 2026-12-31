#include "../include/scope_trace.h"

#include <algorithm>
#include <cmath>

ScopeTrace::ScopeTrace(int capacity, double xMin, double xMax, double yMin, double yMax, bool resizeX)
    : xMin(xMin), xMax(xMax), yMin(yMin), yMax(yMax), m_points(capacity), m_resizeX(resizeX)
{
    /* void */
}

void ScopeTrace::add(double x, double y) {
    const int capacity = static_cast<int>(m_points.size());
    m_points[m_writeIndex] = { x, y };
    m_writeIndex = (m_writeIndex + 1) % capacity;
    m_size = std::min(m_size + 1, capacity);

    const auto grow = [](double v, double *min, double *max) {
        const double margin = std::abs(0.1 * v);
        if (v + margin >= *max) *max = v + margin;
        else if (v - margin <= *min) *min = v - margin;
    };

    grow(y, &yMin, &yMax);
    if (m_resizeX) grow(x, &xMin, &xMax);
}

const ScopeTrace::Point &ScopeTrace::operator[](int i) const {
    const int capacity = static_cast<int>(m_points.size());
    return m_points[(m_writeIndex - m_size + i + capacity) % capacity];
}

void ScopeTrace::shareRangeY(ScopeTrace *a, ScopeTrace *b) {
    a->yMin = b->yMin = std::fmin(a->yMin, b->yMin);
    a->yMax = b->yMax = std::fmax(a->yMax, b->yMax);
}
