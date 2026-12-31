#ifndef ATG_ENGINE_SIM_SIMULATION_CONTROLS_H
#define ATG_ENGINE_SIM_SIMULATION_CONTROLS_H

#include "synthesizer.h"

class Simulator;

// Everything the user sets on a running simulation. Input only writes here, and nothing else
// changes these values in the simulator, so there is no need to read them back from it.
struct SimulationControls {
    double speedControl = 0.0;
    double clutchPressure = 0.0;
    int gear = -1; // Neutral

    bool ignitionEnabled = false;
    bool starterEnabled = false;

    bool dynoEnabled = false;
    bool dynoHold = false;
    double dynoSpeed = 0.0;

    double simulationSpeed = 1.0;
    int simulationFrequency = 10000;

    Synthesizer::AudioParameters audio;

    void applyTo(Simulator *simulator) const;
};

#endif /* ATG_ENGINE_SIM_SIMULATION_CONTROLS_H */
