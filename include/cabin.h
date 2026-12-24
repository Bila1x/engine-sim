#ifndef ATG_ENGINE_SIM_CABIN_H
#define ATG_ENGINE_SIM_CABIN_H

#include <vector>

// Impulse response from outside a car to the driver's ear, with the windows shut
std::vector<float> cabinResponse(double sampleRate);

#endif /* ATG_ENGINE_SIM_CABIN_H */
