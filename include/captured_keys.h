#ifndef ATG_ENGINE_SIM_CAPTURED_KEYS_H
#define ATG_ENGINE_SIM_CAPTURED_KEYS_H

#include <set>

// Keys pressed while a list or dialog has the keyboard. Nothing else may act on them until
// they are released, even if it closes first.
class CapturedKeys {
    public:
        // To be called for every key in every frame, also while nothing captures them. Returns
        // whether the key was just pressed and captured. Holding it doesn't count again, though
        // Windows reports it as pressed again and again.
        bool update(int key, bool capturing, bool down) {
            if (!down) {
                m_down.erase(key);
                m_captured.erase(key);
                return false;
            }

            const bool pressed = m_down.insert(key).second;
            if (pressed && capturing) m_captured.insert(key);

            return pressed && capturing;
        }

        bool contains(int key) const { return m_captured.count(key) != 0; }

    protected:
        std::set<int> m_down;
        std::set<int> m_captured;
};

#endif /* ATG_ENGINE_SIM_CAPTURED_KEYS_H */
