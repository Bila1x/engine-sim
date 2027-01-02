#include "../include/options_menu.h"

#include <algorithm>

void OptionsMenu::open() {
    m_open = true;
}

void OptionsMenu::close() {
    m_open = false;
}

void OptionsMenu::move(int steps) {
    if (!m_open) return;

    constexpr int count = static_cast<int>(Item::Count);
    m_selection = ((m_selection + steps) % count + count) % count;
}

void OptionsMenu::adjust(int steps, bool fine) {
    if (!m_open || steps == 0) return;

    switch (static_cast<Item>(m_selection)) {
        case Item::GearWhineEnabled:
            if ((steps % 2) != 0) {
                m_gearWhineEnabled = !m_gearWhineEnabled;
            }
            break;
        case Item::GearWhineVolume: {
            const float step = fine ? 0.05f : 0.10f;
            setGearWhineVolume(m_gearWhineVolume + static_cast<float>(steps) * step);
            break;
        }
        default:
            break;
    }
}

void OptionsMenu::activate() {
    if (!m_open) return;

    if (static_cast<Item>(m_selection) == Item::GearWhineEnabled) {
        m_gearWhineEnabled = !m_gearWhineEnabled;
    }
}

void OptionsMenu::setGearWhineVolume(float volume) {
    if (!(volume >= 0.0f)) {
        m_gearWhineVolume = 0.0f;
        return;
    }

    m_gearWhineVolume = std::clamp(volume, 0.0f, 2.0f);
}
