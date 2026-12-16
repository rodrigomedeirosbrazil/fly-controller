#pragma once

// A raw 12-bit ADC count this close to full scale means the input is railed
// (floating tap, open lower divider resistor), whatever voltage the divider
// ratio would turn it into.
#define ADC_RAIL_MIN_COUNT 4090

inline bool isAdcRailed(int rawCount) {
    return rawCount >= ADC_RAIL_MIN_COUNT;
}
