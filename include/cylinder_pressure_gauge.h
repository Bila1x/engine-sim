#ifndef ATG_ENGINE_SIM_UI_CYLINDER_PRESSURE_GAUGE_H
#define ATG_ENGINE_SIM_UI_CYLINDER_PRESSURE_GAUGE_H

#include "ui_element.h"

#include "gauge.h"

class CylinderPressureGauge : public UiElement {
    public:
        CylinderPressureGauge();
        virtual ~CylinderPressureGauge();

        virtual void initialize(EngineSimApplication *app);
        virtual void destroy();

        virtual void update(float dt);
        virtual void render();

    protected:
        std::vector<Gauge *> m_gauges;
};

#endif /* ATG_ENGINE_SIM_UI_CYLINDER_PRESSURE_GAUGE_H */
