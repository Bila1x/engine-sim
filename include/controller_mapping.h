#ifndef ATG_ENGINE_SIM_CONTROLLER_MAPPING_H
#define ATG_ENGINE_SIM_CONTROLLER_MAPPING_H

#include "controller_input.h"

#include <iosfwd>
#include <string>

// Action-to-controller-input bindings and dead zones. The defaults match configuration/controller.conf.
class ControllerMapping {
    public:
        enum class Action {
            Throttle,
            Clutch,
            Starter,
            Ignition,
            Dyno,
            RpmHold,
            ShiftUp,
            ShiftDown,
            HoldSpeedUp,
            HoldSpeedDown,
            ScreenNext,
            ScreenPrevious,
            CarList,
            Reload,
            Cabin,
            Pause,
            ViewRotate,
            ViewReset,
            ListUp,
            ListDown,
            ListLoad,
            ListClose,
            Count
        };

        ControllerMapping();

        // Applies entries on top of the current mapping, so a file only needs the lines it
        // changes. Returns false when the file can't be read. Malformed entries are reported
        // in warning and leave their action unchanged.
        bool loadFile(const std::string &path, std::string *warning = nullptr);
        bool parse(
            std::istream &input,
            const std::string &source = "",
            std::string *warning = nullptr);

        // Adds a warning for each input that triggers two actions at once. The car list's
        // actions may share inputs with the others, as only one of the two sets is active.
        void reportSharedInputs(std::string *warning) const;

        static bool isAxis(Action action);
        // Return Count when the action is unbound or uses the other input kind
        ControllerButton getButton(Action action) const;
        ControllerAxis getAxis(Action action) const;

        // The part of the travel that is ignored, from 0 to MaxDeadzone
        float getStickDeadzone() const { return m_stickDeadzone; }
        float getTriggerDeadzone() const { return m_triggerDeadzone; }

        static constexpr float MaxDeadzone = 0.9f;

    protected:
        static constexpr int ActionCount = static_cast<int>(Action::Count);

        struct Binding {
            bool axis = false;
            int value = 0;
        };

        void setDefaults();
        void setButton(Action action, ControllerButton button);
        void setAxis(Action action, ControllerAxis axis);

        Binding m_bindings[ActionCount];
        float m_stickDeadzone = 0.2f;
        float m_triggerDeadzone = 0.03f;
};

#endif /* ATG_ENGINE_SIM_CONTROLLER_MAPPING_H */
