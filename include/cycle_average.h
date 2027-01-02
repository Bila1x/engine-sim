#ifndef ATG_ENGINE_SIM_CYCLE_AVERAGE_H
#define ATG_ENGINE_SIM_CYCLE_AVERAGE_H

#include "constants.h"

#include <algorithm>

// The mean of a value over the last engine cycle (two turns of the crankshaft), weighted by
// crank angle. Takes out everything that repeats with the firing, however slow the engine.
class CycleAverage {
    public:
        // `cycleAngle` is that of Crankshaft::getCycleAngle(), from 0 to 4 pi
        void add(double value, double cycleAngle) {
            const int sector = std::clamp(
                static_cast<int>(Sectors * cycleAngle / (4 * constants::pi)), 0, Sectors - 1);
            if (sector != m_sector) {
                m_sector = sector;
                m_count = 0;

                // Summed anew each time, so that rounding errors can't build up
                m_others = 0;
                for (int i = 0; i < Sectors; ++i) {
                    if (i != sector) m_others += m_means[i];
                }
            }

            ++m_count;
            m_means[sector] += (value - m_means[sector]) / m_count;
        }

        double get() const { return (m_others + m_means[m_sector]) / Sectors; }

    private:
        static constexpr int Sectors = 48; // 15 degrees: several steps each, even at high revs

        double m_means[Sectors] = {};
        double m_others = 0; // Sum of every mean but that of the current sector
        int m_sector = 0;
        int m_count = 0;
};

#endif /* ATG_ENGINE_SIM_CYCLE_AVERAGE_H */
