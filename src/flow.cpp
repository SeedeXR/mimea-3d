// World flow state for the wind/water shaders: Beaufort -> wind speed, sea state -> near-bed orbital velocity and
// wavelength (linear wave theory). Sources: integrations/WIND.md.
#include <algorithm>
#include <cmath>

#include "mimea.h"

namespace mimea {
namespace {
// Midpoints of the WMO Beaufort bands, m/s at 10 m (force 12: 35, the start of the band plus a little).
constexpr float kBeaufortMid[13] = {0.1f, 0.9f, 2.5f, 4.4f, 6.7f, 9.4f, 12.3f, 15.5f, 19.0f, 22.6f, 26.5f, 30.6f, 35.0f};
// NWS / Hong Kong Observatory land criteria, shortened.
const char* const kBeaufortText[13] = {
    "Calm: smoke rises vertically",
    "Light air: smoke drifts",
    "Light breeze: leaves rustle",
    "Gentle breeze: leaves and small twigs in constant motion",
    "Moderate breeze: small branches move",
    "Fresh breeze: small trees in leaf begin to sway",
    "Strong breeze: large branches in motion",
    "Near gale: whole trees in motion",
    "Gale: twigs break off trees",
    "Strong gale: slight structural damage",
    "Storm: trees uprooted",
    "Violent storm: widespread damage",
    "Hurricane force",
};
// East African coast scenarios (research table in WIND.md): wave height, period, depth, current.
const SeaState kSeaStates[] = {
    {"Calm lagoon", 0.1f, 3.0f, 2.0f, 0.05f},
    {"Reef flat", 0.3f, 8.0f, 1.5f, 0.15f},
    {"Exposed monsoon coast", 1.0f, 8.0f, 5.0f, 0.1f},
    {"Tidal channel", 0.2f, 4.0f, 4.0f, 0.4f},
};
}  // namespace

float beaufort_speed(float b) {
    b = std::clamp(b, 0.0f, 12.0f);
    const int i = std::min(11, int(b));
    return kBeaufortMid[i] + (kBeaufortMid[i + 1] - kBeaufortMid[i]) * (b - float(i));
}

const char* beaufort_text(int b) { return kBeaufortText[std::clamp(b, 0, 12)]; }

const SeaState* sea_states(int& count) {
    count = int(sizeof kSeaStates / sizeof kSeaStates[0]);
    return kSeaStates;
}

void wave_at_bed(float wave_height, float period, float depth, float& orbital, float& wavelength) {
    const float g = 9.81f, T = std::max(0.5f, period), h = std::max(0.05f, depth);
    const float w = 2.0f * kPi / T;
    float k = w / std::sqrt(g * h);  // shallow-water start, then fixed point on w^2 = g k tanh(k h)
    for (int i = 0; i < 40; ++i) k = 0.5f * (k + w * w / (g * std::tanh(k * h)));
    wavelength = 2.0f * kPi / k;
    orbital = kPi * std::max(0.0f, wave_height) / (T * std::sinh(k * h));
}

}  // namespace mimea
