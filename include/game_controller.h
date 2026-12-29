#ifndef ATG_ENGINE_SIM_GAME_CONTROLLER_H
#define ATG_ENGINE_SIM_GAME_CONTROLLER_H

#include "controller_input.h"

#include <string>

// The first connected SDL game controller. Call update() once per frame before reading input.
class GameController {
    public:
        static constexpr int ButtonCount = static_cast<int>(ControllerButton::Count);
        static constexpr int AxisCount = static_cast<int>(ControllerAxis::Count);

        GameController();
        ~GameController();

        GameController(const GameController &) = delete;
        GameController &operator=(const GameController &) = delete;

        void initialize();

        // The part of the travel that is ignored, from 0 to below 1. The rest is stretched to
        // cover the whole range.
        void setDeadzones(float stick, float trigger);

        void update();
        void shutdown();

        bool justConnected() const { return m_justConnected; }
        bool justDisconnected() const { return m_justDisconnected; }
        const std::string &getName() const { return m_name; }

        bool isDown(ControllerButton button) const;
        bool wasPressed(ControllerButton button) const;
        float getAxis(ControllerAxis axis) const;

    protected:
        void scan();
        void close();

        void *m_controller;
        bool m_initialized;
        bool m_justConnected;
        bool m_justDisconnected;
        int m_failedOpenId;
        int m_scanDelay;
        std::string m_name;
        bool m_current[ButtonCount];
        bool m_previous[ButtonCount];
        float m_axes[AxisCount];
        float m_stickDeadzone = 0.0f;
        float m_triggerDeadzone = 0.0f;
};

#endif /* ATG_ENGINE_SIM_GAME_CONTROLLER_H */
