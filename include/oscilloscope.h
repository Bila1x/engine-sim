#ifndef ATG_ENGINE_SIM_OSCILLOSCOPE_H
#define ATG_ENGINE_SIM_OSCILLOSCOPE_H

#include "scope_trace.h"
#include "ui_element.h"

#include <vector>

class Oscilloscope : public UiElement {
    public:
        Oscilloscope();
        virtual ~Oscilloscope();

        virtual void initialize(EngineSimApplication *app);

        virtual void update(float dt);
        virtual void render();
        void render(const Bounds &bounds);

        Point dataPointToRenderPosition(
            const ScopeTrace::Point &p,
            const Bounds &bounds) const;

        // Drawn by render(). One that is part of a snapshot has to be set again for every frame.
        const ScopeTrace *m_trace;

        double m_lineWidth;
        bool m_drawReverse;
        bool m_drawZero;

        ysVector i_color;

    protected:
        std::vector<Point> m_renderBuffer;
};

#endif /* ATG_ENGINE_SIM_OSCILLOSCOPE_H */
