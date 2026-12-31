#include "../include/simulation_controls.h"

#include "../include/simulator.h"

void SimulationControls::applyTo(Simulator *simulator) const {
    simulator->getEngine()->setSpeedControl(speedControl);
    simulator->getEngine()->getIgnitionModule()->m_enabled = ignitionEnabled;
    simulator->m_starterMotor.m_enabled = starterEnabled;

    simulator->m_dyno.m_enabled = dynoEnabled;
    simulator->m_dyno.m_hold = dynoHold;
    simulator->m_dyno.m_rotationSpeed = dynoSpeed;

    // Changing gear recalculates the speed of the drivetrain, even if it is the same gear
    Transmission *transmission = simulator->getTransmission();
    if (gear != transmission->getGear()) transmission->changeGear(gear);
    transmission->setClutchPressure(clutchPressure);

    simulator->setSimulationSpeed(simulationSpeed);
    simulator->setSimulationFrequency(simulationFrequency);
    simulator->synthesizer().setAudioParameters(audio);
}
