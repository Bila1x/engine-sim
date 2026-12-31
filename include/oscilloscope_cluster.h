#ifndef ATG_ENGINE_SIM_OSCILLOSCOPE_CLUSTER_H
#define ATG_ENGINE_SIM_OSCILLOSCOPE_CLUSTER_H

#include "ui_element.h"

#include "oscilloscope.h"

class OscilloscopeCluster : public UiElement {
    private:
        static constexpr int MaxLayeredScopes = 5;

    public:
        OscilloscopeCluster();
        virtual ~OscilloscopeCluster();

        virtual void initialize(EngineSimApplication *app);
        virtual void destroy();
        virtual void signal(UiElement *element, Event event);

        virtual void update(float dt);
        virtual void render();

    protected:
        void renderScope(
            Oscilloscope *osc,
            const Bounds &bounds,
            const std::string &title,
            bool overlay=false);

        // The scopes that follow the frames, not the steps of the simulation
        ScopeTrace m_torqueTrace;
        ScopeTrace m_powerTrace;
        ScopeTrace m_sparkAdvanceTrace;

        Oscilloscope
            *m_torqueScope,
            *m_powerScope,
            *m_audioWaveformScope,
            *m_exhaustValveLiftScope,
            *m_intakeValveLiftScope,
            *m_cylinderPressureScope,
            *m_totalExhaustFlowScope,
            *m_exhaustFlowScope,
            *m_intakeFlowScope,
            *m_cylinderMoleculesScope,
            *m_sparkAdvanceScope,
            *m_pvScope,
            *m_currentFocusScopes[MaxLayeredScopes];
        float m_updatePeriod;
        float m_updateTimer;

        double m_torque;
        double m_power;

        std::string m_powerUnits;
        std::string m_torqueUnits;

};

#endif /* ATG_ENGINE_SIM_OSCILLOSCOPE_CLUSTER_H */
