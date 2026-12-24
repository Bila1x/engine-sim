#ifndef ATG_ENGINE_SIM_CAR_LIST_H
#define ATG_ENGINE_SIM_CAR_LIST_H

#include <string>
#include <vector>

// The cars that can be loaded without editing main.mr, and the one selected in the app's list
class CarList {
    public:
        struct Car {
            std::string name;
            std::string script; // Absolute path
        };

    public:
        // A script that does for a car what main.mr does for the one it imports
        static std::string mainScript(const std::string &carScript);

        // Reads the folders again, and selects the given car if it is still there
        void open(const std::string &dataRoot, const std::string &currentScript);
        void close();

        // Moves the selection, from either end of the list to the other
        void move(int steps);

        // The list stays open until the selected car has loaded, or to show why it didn't
        void startLoading();
        void finishLoading(const std::string &error);

        bool isOpen() const { return m_state != State::Closed; }
        bool isLoading() const { return m_state == State::Loading; }

        const std::vector<Car> &getCars() const { return m_cars; }
        int getSelection() const { return m_selection; }
        const std::string &getError() const { return m_error; }

    protected:
        enum class State {
            Closed,
            Open,
            Loading
        };

        std::vector<Car> m_cars;
        int m_selection = 0;
        State m_state = State::Closed;
        std::string m_error;
};

#endif /* ATG_ENGINE_SIM_CAR_LIST_H */
