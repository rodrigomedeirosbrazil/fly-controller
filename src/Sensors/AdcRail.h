#pragma once

// The ADS1115 runs from 3.3 V on every board, so its input clamps near 3.3 V,
// well below its 4.096 V full scale. A pin this close to the supply is railed
// (open lower divider resistor, or a pack too high for the divider), whatever
// pack voltage the ratio turns it into. A real pack stays under it: 115 V
// through the 24S dividers (ratio 36.5 to 37) is 3.15 V.
#define ADC_RAIL_MIN_PIN_VOLTS 3.2

inline bool isAdcRailed(double pinVolts) {
    return pinVolts >= ADC_RAIL_MIN_PIN_VOLTS;
}
