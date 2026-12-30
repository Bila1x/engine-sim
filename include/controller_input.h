#ifndef ATG_ENGINE_SIM_CONTROLLER_INPUT_H
#define ATG_ENGINE_SIM_CONTROLLER_INPUT_H

enum class ControllerButton {
    A, B, X, Y,
    Back, Start,
    LeftStick, RightStick,
    LeftShoulder, RightShoulder,
    DpadUp, DpadDown, DpadLeft, DpadRight,
    Count
};

enum class ControllerAxis {
    LeftX, LeftY, RightX, RightY,
    LeftTrigger, RightTrigger,
    Count
};

#endif /* ATG_ENGINE_SIM_CONTROLLER_INPUT_H */
