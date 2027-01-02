#ifndef ATG_ENGINE_SIM_OPTIONS_MENU_H
#define ATG_ENGINE_SIM_OPTIONS_MENU_H

// State and input handling for the in-app options menu.
class OptionsMenu {
    public:
        enum class Item {
            GearWhineEnabled = 0,
            GearWhineVolume = 1,
            Count = 2
        };

    public:
        void open();
        void close();
        bool isOpen() const { return m_open; }

        void move(int steps);
        void adjust(int steps, bool fine = false);
        void activate();

        int getSelection() const { return m_selection; }

        bool isGearWhineEnabled() const { return m_gearWhineEnabled; }
        void setGearWhineEnabled(bool enabled) { m_gearWhineEnabled = enabled; }

        float getGearWhineVolume() const { return m_gearWhineVolume; }
        void setGearWhineVolume(float volume);

    protected:
        bool m_open = false;
        int m_selection = 0;
        bool m_gearWhineEnabled = true;
        float m_gearWhineVolume = 1.0f;
};

#endif /* ATG_ENGINE_SIM_OPTIONS_MENU_H */
