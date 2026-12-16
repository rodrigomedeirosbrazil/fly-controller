#pragma once

#include <stdint.h>

// State of charge from the resting pack voltage, through the per-cell curve.
// Pure: host-tested in test/CellSocTest.cpp.
inline uint8_t socFromPackMilliVolts(uint32_t packMv, uint8_t seriesCells) {
    if (seriesCells == 0) return 0;
    const uint32_t cellMilliVolts = packMv / seriesCells;

    // NMC (LiNiMnCoO₂) OCV-vs-SoC discharge curve — calibrated for LG P34B cell.
    // Percentages represent fraction of rated capacity (4.20V → 2.50V at 1C) remaining.
    // Key differences from LiPo/LCO: rated cutoff is 2.50V (not ~3.0V), and there is
    // meaningful capacity in the 3.0–3.2V tail that LCO does not have.
    struct VoltToSoC {
        uint16_t mv;
        uint8_t soc;
    };

    static const VoltToSoC curve[] = {
        {4200, 100}, {4175, 99}, {4150, 97}, {4125, 94},
        {4100, 91},  {4075, 88}, {4050, 87},
        {4000, 85},
        {3950, 79},  {3900, 72}, {3850, 64},
        {3800, 56},  {3750, 48}, {3700, 40},
        {3650, 32},  {3600, 24}, {3550, 17},
        {3500, 11},  {3450, 7},  {3400, 5},
        {3300, 3},   {3200, 2},  {3150, 1},
        {3000, 0},   {2500, 0}   // 2500 mV = rated cutoff voltage
    };

    const int curveSize = sizeof(curve) / sizeof(VoltToSoC);

    // Linear interpolation between curve points
    for (int i = 0; i < curveSize - 1; i++) {
        const int32_t v1 = curve[i].mv;
        const int32_t v2 = curve[i + 1].mv;

        if ((int32_t) cellMilliVolts >= v2 && (int32_t) cellMilliVolts <= v1) {
            const int32_t soc1 = curve[i].soc;
            const int32_t soc2 = curve[i + 1].soc;

            const int32_t soc = soc1 - ((v1 - (int32_t) cellMilliVolts) * (soc1 - soc2)) / (v1 - v2);
            if (soc < 0) return 0;
            if (soc > 100) return 100;
            return (uint8_t) soc;
        }
    }

    // Out of range
    return (cellMilliVolts > 4200) ? 100 : 0;
}
