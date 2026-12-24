#include "../include/cabin.h"

#include "../include/constants.h"

#include <cmath>

// A box with sound coming in at the back, in metres: firewall to rear window, width, height.
// Plausible for a mid-size car, and placed so that the level in each third-octave band from
// 50 to 1600 Hz is within about 3 dB of that measured in a small hatchback
// (docs/simulator-notes.md). Above that, it lets through 3 to 9 dB too much.
constexpr double Size[] = { 2.1, 1.4, 1.1 };
constexpr double Source[] = { 2.0, 0.35, 0.2 };
constexpr double Ear[] = { 1.2, 0.35, 0.9 };
constexpr double Reflected = 0.78; // By each surface
constexpr double Seconds = 0.12; // Later reflections are too faint to matter
constexpr double PanelResonance = 50; // Hz. Below it, the body's stiffness blocks the sound
constexpr double PanelCutoff = 300; // Hz. Above it, the body's mass does. Raise it for a clearer sound

namespace {

struct Image {
    double distance; // From the ear, along one axis
    double gain;
};

// Each reflection sounds like a mirror image of the source
std::vector<Image> mirror(int axis, double reach) {
    std::vector<Image> images;
    const int count = static_cast<int>(reach / (2 * Size[axis])) + 1;
    for (int n = -count; n <= count; ++n) {
        const double room = 2 * n * Size[axis] - Ear[axis];
        images.push_back({ room + Source[axis], std::pow(Reflected, std::abs(2 * n)) });
        images.push_back({ room - Source[axis], std::pow(Reflected, std::abs(2 * n - 1)) });
    }

    return images;
}

} /* namespace */

std::vector<float> cabinResponse(double sampleRate) {
    constexpr double SpeedOfSound = 343;
    const double reach = Seconds * SpeedOfSound;

    std::vector<double> room(static_cast<size_t>(Seconds * sampleRate) + 1, 0.0);
    const std::vector<Image> ys = mirror(1, reach), zs = mirror(2, reach);
    for (const Image &x : mirror(0, reach)) {
        for (const Image &y : ys) {
            for (const Image &z : zs) {
                const double distance = std::sqrt(
                    x.distance * x.distance + y.distance * y.distance + z.distance * z.distance);
                if (distance >= reach) continue;
                room[static_cast<size_t>(distance / SpeedOfSound * sampleRate)] += x.gain * y.gain * z.gain / distance;
            }
        }
    }

    // The body: a low-pass, then a second-order high-pass
    const double smoothing = 1 - std::exp(-2 * constants::pi * PanelCutoff / sampleRate);
    const double w = 2 * constants::pi * PanelResonance / sampleRate;
    const double alpha = std::sin(w) / 2;
    double in = 0, in1 = 0, in2 = 0, out1 = 0, out2 = 0;
    for (double &sample : room) {
        in += smoothing * (sample - in);
        const double out = ((1 + std::cos(w)) / 2 * (in - 2 * in1 + in2)
            + 2 * std::cos(w) * out1 - (1 - alpha) * out2) / (1 + alpha);
        in2 = in1;
        in1 = in;
        out2 = out1;
        sample = out1 = out;
    }

    // Keep the lows as loud as outside, so that switching compares the sound and not the level
    double power = 0;
    int count = 0;
    for (double frequency = 50; frequency <= 200; frequency += 5, ++count) {
        double re = 0, im = 0;
        for (size_t i = 0; i < room.size(); ++i) {
            const double angle = 2 * constants::pi * frequency * i / sampleRate;
            re += room[i] * std::cos(angle);
            im += room[i] * std::sin(angle);
        }

        power += re * re + im * im;
    }

    const double gain = std::sqrt(count / power);
    std::vector<float> response;
    for (double sample : room) response.push_back(static_cast<float>(gain * sample));
    return response;
}
