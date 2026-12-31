#include "../include/controller_mapping.h"

#include <cctype>
#include <fstream>
#include <locale>
#include <sstream>

namespace {

struct ActionInfo {
    ControllerMapping::Action action;
    const char *name;
    bool axis;
    int defaultInput;
};

const ActionInfo ActionInfos[] = {
    { ControllerMapping::Action::Throttle, "throttle",
        true, static_cast<int>(ControllerAxis::RightTrigger) },
    { ControllerMapping::Action::Clutch, "clutch",
        true, static_cast<int>(ControllerAxis::LeftTrigger) },
    { ControllerMapping::Action::Starter, "starter",
        false, static_cast<int>(ControllerButton::A) },
    { ControllerMapping::Action::Ignition, "ignition",
        false, static_cast<int>(ControllerButton::B) },
    { ControllerMapping::Action::Dyno, "dyno",
        false, static_cast<int>(ControllerButton::X) },
    { ControllerMapping::Action::RpmHold, "rpm_hold",
        false, static_cast<int>(ControllerButton::Y) },
    { ControllerMapping::Action::ShiftUp, "shift_up",
        false, static_cast<int>(ControllerButton::RightShoulder) },
    { ControllerMapping::Action::ShiftDown, "shift_down",
        false, static_cast<int>(ControllerButton::LeftShoulder) },
    { ControllerMapping::Action::HoldSpeedUp, "hold_speed_up",
        false, static_cast<int>(ControllerButton::DpadUp) },
    { ControllerMapping::Action::HoldSpeedDown, "hold_speed_down",
        false, static_cast<int>(ControllerButton::DpadDown) },
    { ControllerMapping::Action::ScreenNext, "screen_next",
        false, static_cast<int>(ControllerButton::DpadRight) },
    { ControllerMapping::Action::ScreenPrevious, "screen_previous",
        false, static_cast<int>(ControllerButton::DpadLeft) },
    { ControllerMapping::Action::CarList, "car_list",
        false, static_cast<int>(ControllerButton::Back) },
    { ControllerMapping::Action::Reload, "reload",
        false, static_cast<int>(ControllerButton::Start) },
    { ControllerMapping::Action::Cabin, "cabin",
        false, static_cast<int>(ControllerButton::LeftStick) },
    { ControllerMapping::Action::Pause, "pause",
        false, static_cast<int>(ControllerButton::Count) },
    { ControllerMapping::Action::ViewRotate, "view_rotate",
        true, static_cast<int>(ControllerAxis::RightX) },
    { ControllerMapping::Action::ViewReset, "view_reset",
        false, static_cast<int>(ControllerButton::RightStick) },
    { ControllerMapping::Action::ListUp, "list_up",
        false, static_cast<int>(ControllerButton::DpadUp) },
    { ControllerMapping::Action::ListDown, "list_down",
        false, static_cast<int>(ControllerButton::DpadDown) },
    { ControllerMapping::Action::ListLoad, "list_load",
        false, static_cast<int>(ControllerButton::A) },
    { ControllerMapping::Action::ListClose, "list_close",
        false, static_cast<int>(ControllerButton::B) },
};

struct ButtonInfo {
    const char *name;
    ControllerButton button;
};

const ButtonInfo ButtonInfos[] = {
    { "a", ControllerButton::A },
    { "b", ControllerButton::B },
    { "x", ControllerButton::X },
    { "y", ControllerButton::Y },
    { "back", ControllerButton::Back },
    { "start", ControllerButton::Start },
    { "leftstick", ControllerButton::LeftStick },
    { "rightstick", ControllerButton::RightStick },
    { "leftshoulder", ControllerButton::LeftShoulder },
    { "rightshoulder", ControllerButton::RightShoulder },
    { "dpadup", ControllerButton::DpadUp },
    { "dpaddown", ControllerButton::DpadDown },
    { "dpadleft", ControllerButton::DpadLeft },
    { "dpadright", ControllerButton::DpadRight },
    { "none", ControllerButton::Count },
};

struct AxisInfo {
    const char *name;
    ControllerAxis axis;
};

const AxisInfo AxisInfos[] = {
    { "leftx", ControllerAxis::LeftX },
    { "lefty", ControllerAxis::LeftY },
    { "rightx", ControllerAxis::RightX },
    { "righty", ControllerAxis::RightY },
    { "lefttrigger", ControllerAxis::LeftTrigger },
    { "righttrigger", ControllerAxis::RightTrigger },
    { "none", ControllerAxis::Count },
};

std::string trim(const std::string &text) {
    const std::string whitespace = " \t\r\n";
    const size_t start = text.find_first_not_of(whitespace);
    if (start == std::string::npos) return "";

    const size_t end = text.find_last_not_of(whitespace);
    return text.substr(start, end - start + 1);
}

std::string lower(std::string text) {
    for (char &c : text) {
        c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
    }

    return text;
}

const ActionInfo *findAction(const std::string &name) {
    for (const ActionInfo &info : ActionInfos) {
        if (name == info.name) return &info;
    }

    return nullptr;
}

bool findButton(const std::string &name, ControllerButton *button) {
    for (const ButtonInfo &info : ButtonInfos) {
        if (name == info.name) {
            *button = info.button;
            return true;
        }
    }

    return false;
}

bool findAxis(const std::string &name, ControllerAxis *axis) {
    for (const AxisInfo &info : AxisInfos) {
        if (name == info.name) {
            *axis = info.axis;
            return true;
        }
    }

    return false;
}

bool parseDeadzone(const std::string &text, float *deadzone) {
    std::istringstream stream(text);
    stream.imbue(std::locale::classic()); // A decimal point, whatever the user's language

    float value;
    if (!(stream >> value) || !stream.eof()) return false;
    if (!(value >= 0.0f && value <= ControllerMapping::MaxDeadzone)) return false;

    *deadzone = value;
    return true;
}

void addWarning(std::string *warning, const std::string &message) {
    if (warning == nullptr) return;
    if (!warning->empty()) *warning += '\n';
    *warning += message;
}

} /* namespace */

ControllerMapping::ControllerMapping() {
    setDefaults();
}

void ControllerMapping::setDefaults() {
    for (const ActionInfo &info : ActionInfos) {
        if (info.axis) setAxis(info.action, static_cast<ControllerAxis>(info.defaultInput));
        else setButton(info.action, static_cast<ControllerButton>(info.defaultInput));
    }
}

void ControllerMapping::setButton(Action action, ControllerButton button) {
    Binding &binding = m_bindings[static_cast<int>(action)];
    binding.axis = false;
    binding.value = static_cast<int>(button);
}

void ControllerMapping::setAxis(Action action, ControllerAxis axis) {
    Binding &binding = m_bindings[static_cast<int>(action)];
    binding.axis = true;
    binding.value = static_cast<int>(axis);
}

bool ControllerMapping::isAxis(Action action) {
    for (const ActionInfo &info : ActionInfos) {
        if (info.action == action) return info.axis;
    }

    return false;
}

ControllerButton ControllerMapping::getButton(Action action) const {
    const Binding &binding = m_bindings[static_cast<int>(action)];
    return binding.axis ? ControllerButton::Count : static_cast<ControllerButton>(binding.value);
}

ControllerAxis ControllerMapping::getAxis(Action action) const {
    const Binding &binding = m_bindings[static_cast<int>(action)];
    return binding.axis ? static_cast<ControllerAxis>(binding.value) : ControllerAxis::Count;
}

bool ControllerMapping::parse(
    std::istream &input,
    const std::string &source,
    std::string *warning)
{
    std::string line;
    int lineNumber = 0;
    const std::string prefix = source.empty() ? "" : source + ":";

    while (std::getline(input, line)) {
        ++lineNumber;
        const size_t comment = line.find_first_of("#;");
        if (comment != std::string::npos) line.erase(comment);

        const std::string text = trim(line);
        if (text.empty()) continue;

        const std::string where = prefix + std::to_string(lineNumber) + ": ";
        const size_t separator = text.find('=');
        if (separator == std::string::npos) {
            addWarning(warning, where + "expected action = input");
            continue;
        }

        const std::string actionName = lower(trim(text.substr(0, separator)));
        const std::string inputName = lower(trim(text.substr(separator + 1)));

        if (actionName == "stick_deadzone" || actionName == "trigger_deadzone") {
            float &deadzone = actionName == "stick_deadzone" ? m_stickDeadzone : m_triggerDeadzone;
            if (!parseDeadzone(inputName, &deadzone)) {
                addWarning(warning,
                    where + "'" + actionName + "' needs a number from 0 to 0.9, got '" + inputName + "'");
            }

            continue;
        }

        const ActionInfo *action = findAction(actionName);
        if (action == nullptr) {
            addWarning(warning, where + "unknown action '" + actionName + "'");
            continue;
        }

        if (action->axis) {
            ControllerAxis axis;
            if (!findAxis(inputName, &axis)) {
                addWarning(warning, where + "'" + actionName + "' needs an axis, got '" + inputName + "'");
                continue;
            }

            setAxis(action->action, axis);
        }
        else {
            ControllerButton button;
            if (!findButton(inputName, &button)) {
                addWarning(warning, where + "'" + actionName + "' needs a button, got '" + inputName + "'");
                continue;
            }

            setButton(action->action, button);
        }
    }

    return true;
}

void ControllerMapping::reportSharedInputs(std::string *warning) const {
    const auto inList = [](const ActionInfo &info) { return info.action >= Action::ListUp; };
    const auto isUnbound = [](const Binding &binding) {
        return binding.axis
            ? binding.value == static_cast<int>(ControllerAxis::Count)
            : binding.value == static_cast<int>(ControllerButton::Count);
    };

    for (const ActionInfo &a : ActionInfos) {
        for (const ActionInfo &b : ActionInfos) {
            if (a.action >= b.action || inList(a) != inList(b)) continue;

            const Binding &x = m_bindings[static_cast<int>(a.action)];
            const Binding &y = m_bindings[static_cast<int>(b.action)];
            if (isUnbound(x) || isUnbound(y)) continue;
            if (x.axis == y.axis && x.value == y.value) {
                addWarning(warning, std::string("'") + a.name + "' and '" + b.name + "' share an input");
            }
        }
    }
}

bool ControllerMapping::loadFile(const std::string &path, std::string *warning) {
    std::ifstream file(path);
    if (!file) {
        addWarning(warning, "Can't read " + path);
        return false;
    }

    return parse(file, path, warning);
}
