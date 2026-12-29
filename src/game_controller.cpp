#include "../include/game_controller.h"

#include <cmath>
#include <cstdio>
#include <cstring>

#if !defined(_WIN32)
#include <SDL.h>

namespace {

float normalizeStick(Sint16 value, float deadzone) {
    float x = value / 32767.0f;
    if (x < -1.0f) x = -1.0f;
    else if (x > 1.0f) x = 1.0f;

    const float magnitude = std::fabs(x);
    if (magnitude <= deadzone) return 0.0f;

    const float scaled = (magnitude - deadzone) / (1.0f - deadzone);
    return x < 0.0f ? -scaled : scaled;
}

float normalizeTrigger(Sint16 value, float deadzone) {
    float x = value / 32767.0f;
    if (x <= deadzone) return 0.0f;
    if (x > 1.0f) x = 1.0f;

    return (x - deadzone) / (1.0f - deadzone);
}

const SDL_GameControllerButton ButtonMap[GameController::ButtonCount] = {
    SDL_CONTROLLER_BUTTON_A,
    SDL_CONTROLLER_BUTTON_B,
    SDL_CONTROLLER_BUTTON_X,
    SDL_CONTROLLER_BUTTON_Y,
    SDL_CONTROLLER_BUTTON_BACK,
    SDL_CONTROLLER_BUTTON_START,
    SDL_CONTROLLER_BUTTON_LEFTSTICK,
    SDL_CONTROLLER_BUTTON_RIGHTSTICK,
    SDL_CONTROLLER_BUTTON_LEFTSHOULDER,
    SDL_CONTROLLER_BUTTON_RIGHTSHOULDER,
    SDL_CONTROLLER_BUTTON_DPAD_UP,
    SDL_CONTROLLER_BUTTON_DPAD_DOWN,
    SDL_CONTROLLER_BUTTON_DPAD_LEFT,
    SDL_CONTROLLER_BUTTON_DPAD_RIGHT
};

const SDL_GameControllerAxis AxisMap[GameController::AxisCount] = {
    SDL_CONTROLLER_AXIS_LEFTX,
    SDL_CONTROLLER_AXIS_LEFTY,
    SDL_CONTROLLER_AXIS_RIGHTX,
    SDL_CONTROLLER_AXIS_RIGHTY,
    SDL_CONTROLLER_AXIS_TRIGGERLEFT,
    SDL_CONTROLLER_AXIS_TRIGGERRIGHT
};

} /* namespace */
#endif /* !defined(_WIN32) */

GameController::GameController()
    : m_controller(nullptr)
    , m_initialized(false)
    , m_justConnected(false)
    , m_justDisconnected(false)
    , m_failedOpenId(-1)
    , m_scanDelay(0)
{
    std::memset(m_current, 0, sizeof(m_current));
    std::memset(m_previous, 0, sizeof(m_previous));
    std::memset(m_axes, 0, sizeof(m_axes));
}

GameController::~GameController() {
    shutdown();
}

void GameController::initialize() {
#if !defined(_WIN32)
    if (m_initialized) return;
    if (SDL_InitSubSystem(SDL_INIT_GAMECONTROLLER) != 0) {
        fprintf(stderr, "Can't initialize SDL game controllers: %s\n", SDL_GetError());
        return;
    }

    m_initialized = true;
#endif
}

void GameController::setDeadzones(float stick, float trigger) {
    m_stickDeadzone = stick;
    m_triggerDeadzone = trigger;
}

void GameController::shutdown() {
#if !defined(_WIN32)
    close();
    if (m_initialized) {
        SDL_QuitSubSystem(SDL_INIT_GAMECONTROLLER);
        m_initialized = false;
    }
#else
    close();
#endif

    m_justConnected = false;
    m_justDisconnected = false;
    m_failedOpenId = -1;
    m_scanDelay = 0;
    std::memset(m_current, 0, sizeof(m_current));
    std::memset(m_previous, 0, sizeof(m_previous));
    std::memset(m_axes, 0, sizeof(m_axes));
}

void GameController::close() {
#if !defined(_WIN32)
    if (m_controller != nullptr) {
        SDL_GameControllerClose(static_cast<SDL_GameController *>(m_controller));
        m_controller = nullptr;
    }
#endif

    m_name.clear();
}

void GameController::scan() {
#if !defined(_WIN32)
    const int joystickCount = SDL_NumJoysticks();
    for (int i = 0; i < joystickCount; ++i) {
        if (!SDL_IsGameController(i)) continue;

        const int instanceId = static_cast<int>(SDL_JoystickGetDeviceInstanceID(i));
        SDL_GameController *controller = SDL_GameControllerOpen(i);
        if (controller == nullptr) {
            if (instanceId != m_failedOpenId) {
                fprintf(stderr, "Can't open controller %d: %s\n", i, SDL_GetError());
                m_failedOpenId = instanceId;
            }

            m_scanDelay = 60;
            continue;
        }

        m_failedOpenId = -1;
        m_scanDelay = 0;
        m_controller = controller;
        m_justConnected = true;

        const char *name = SDL_GameControllerName(controller);
        m_name = name != nullptr ? name : "Game controller";
        return;
    }
#endif
}

void GameController::update() {
    m_justConnected = false;
    m_justDisconnected = false;

    std::memcpy(m_previous, m_current, sizeof(m_current));
    std::memset(m_current, 0, sizeof(m_current));
    std::memset(m_axes, 0, sizeof(m_axes));

#if !defined(_WIN32)
    if (!m_initialized) return;

    SDL_GameControllerUpdate();

    SDL_GameController *controller = static_cast<SDL_GameController *>(m_controller);
    if (controller != nullptr && !SDL_GameControllerGetAttached(controller)) {
        close();
        m_justDisconnected = true;
        return;
    }

    if (m_controller == nullptr) {
        if (m_scanDelay > 0) --m_scanDelay;
        else scan();
    }

    controller = static_cast<SDL_GameController *>(m_controller);
    if (controller == nullptr) return;

    for (int i = 0; i < ButtonCount; ++i) {
        m_current[i] = SDL_GameControllerGetButton(controller, ButtonMap[i]) != 0;
    }

    for (int i = 0; i < AxisCount; ++i) {
        const Sint16 value = SDL_GameControllerGetAxis(controller, AxisMap[i]);
        const bool trigger = AxisMap[i] == SDL_CONTROLLER_AXIS_TRIGGERLEFT
            || AxisMap[i] == SDL_CONTROLLER_AXIS_TRIGGERRIGHT;
        m_axes[i] = trigger
            ? normalizeTrigger(value, m_triggerDeadzone)
            : normalizeStick(value, m_stickDeadzone);
    }
#endif
}

bool GameController::isDown(ControllerButton button) const {
    const int index = static_cast<int>(button);
    return index >= 0 && index < ButtonCount && m_current[index];
}

bool GameController::wasPressed(ControllerButton button) const {
    const int index = static_cast<int>(button);
    return index >= 0 && index < ButtonCount && m_current[index] && !m_previous[index];
}

float GameController::getAxis(ControllerAxis axis) const {
    const int index = static_cast<int>(axis);
    return index >= 0 && index < AxisCount ? m_axes[index] : 0.0f;
}
