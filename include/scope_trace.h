#ifndef ATG_ENGINE_SIM_SCOPE_TRACE_H
#define ATG_ENGINE_SIM_SCOPE_TRACE_H

#include <vector>

// The last points of an oscilloscope, and the range they are drawn in, which grows to fit them
class ScopeTrace {
    public:
        struct Point {
            double x, y;
        };

    public:
        ScopeTrace() = default;
        ScopeTrace(int capacity, double xMin, double xMax, double yMin, double yMax, bool resizeX = false);

        void add(double x, double y);

        int size() const { return m_size; }
        const Point &operator[](int i) const; // Oldest first

        // Gives both the range of values that covers the two
        static void shareRangeY(ScopeTrace *a, ScopeTrace *b);

        double xMin = 0;
        double xMax = 0;
        double yMin = 0;
        double yMax = 0;

    private:
        std::vector<Point> m_points;
        int m_writeIndex = 0;
        int m_size = 0;
        bool m_resizeX = false;
};

#endif /* ATG_ENGINE_SIM_SCOPE_TRACE_H */
