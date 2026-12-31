#ifndef ATG_ENGINE_SIM_FIRING_ORDER_DISPLAY_H
#define ATG_ENGINE_SIM_FIRING_ORDER_DISPLAY_H

#include "ui_element.h"

#include "gauge.h"

#include <vector>

class FiringOrderDisplay : public UiElement {
    public:
        FiringOrderDisplay();
        virtual ~FiringOrderDisplay();

        virtual void initialize(EngineSimApplication *app);
        virtual void destroy();

        virtual void update(float dt);
        virtual void render();

    protected:
        std::vector<float> m_cylinderLit;
};

#endif /* ATG_ENGINE_SIM_FIRING_ORDER_DISPLAY_H */
