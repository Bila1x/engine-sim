#include "../include/car_list.h"

#include <algorithm>
#include <filesystem>
#include <fstream>
#include <regex>
#include <system_error>

namespace fs = std::filesystem;

// Parts shared by several engines, and engines that leave the vehicle to the user, have none
static bool hasMainNode(const fs::path &script) {
    static const std::regex mainNode("^\\s*public\\s+node\\s+main\\b");

    std::ifstream file(script);
    std::string line;
    while (std::getline(file, line)) {
        if (std::regex_search(line, mainNode)) return true;
    }

    return false;
}

// Every car in the subfolders of a folder, which may not exist
static std::vector<CarList::Car> findCars(const fs::path &folder) {
    std::vector<CarList::Car> cars;
    std::error_code ignored;
    for (const auto &subfolder : fs::directory_iterator(folder, ignored)) {
        for (const auto &file : fs::directory_iterator(subfolder.path(), ignored)) {
            const fs::path &path = file.path();
            const bool hidden = path.filename().string()[0] == '.'; // Such as those of `./sim tune`
            if (hidden || path.extension() != ".mr" || !hasMainNode(path)) continue;

            // Scripts treat a backslash as an escape, so use forward slashes on Windows too
            cars.push_back({
                (subfolder.path().filename() / path.stem()).generic_string(),
                path.generic_string() });
        }
    }

    std::sort(cars.begin(), cars.end(), [](const CarList::Car &a, const CarList::Car &b) {
        return a.name < b.name;
    });

    return cars;
}

std::string CarList::mainScript(const std::string &carScript) {
    return
        "import \"engine_sim.mr\"\n"
        "import \"" + carScript + "\"\n"
        "main()\n";
}

void CarList::open(const std::string &dataRoot, const std::string &currentScript) {
    const fs::path root = fs::absolute(dataRoot);
    m_cars = findCars(root / "cars");
    const std::vector<Car> bundled = findCars(root / "assets" / "engines");
    m_cars.insert(m_cars.end(), bundled.begin(), bundled.end());

    const auto current = std::find_if(m_cars.begin(), m_cars.end(), [&](const Car &car) {
        return car.script == currentScript;
    });
    m_selection = (current != m_cars.end())
        ? static_cast<int>(current - m_cars.begin())
        : 0;

    m_error = "";
    m_state = State::Open;
}

void CarList::close() {
    if (m_state == State::Open) m_state = State::Closed;
}

void CarList::move(int steps) {
    if (m_state != State::Open || m_cars.empty()) return;

    const int count = static_cast<int>(m_cars.size());
    m_selection = ((m_selection + steps) % count + count) % count;
    m_error = "";
}

void CarList::startLoading() {
    if (m_state == State::Open && !m_cars.empty()) m_state = State::Loading;
}

void CarList::finishLoading(const std::string &error) {
    m_error = error;
    m_state = error.empty() ? State::Closed : State::Open;
}
