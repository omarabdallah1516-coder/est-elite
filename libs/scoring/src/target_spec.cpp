#include "est/scoring/target_spec.hpp"

#include <algorithm>
#include <cmath>
#include <string>

namespace est::scoring {

std::string_view to_string(Discipline discipline) noexcept {
    switch (discipline) {
        case Discipline::AirPistol10m:
            return "AIR_PISTOL_10M";
        case Discipline::AirRifle10m:
            return "AIR_RIFLE_10M";
    }
    return "INVALID";
}

TargetSpec validated(TargetSpec spec) {
    auto fail = [&spec](const std::string& message) {
        throw TargetSpecError("target spec '" + spec.code + "' " + spec.version + ": " + message);
    };
    if (spec.code.empty() || spec.version.empty()) {
        fail("code and version are required");
    }
    if (spec.citations.empty()) {
        fail("at least one source citation is required");
    }
    if (!(spec.projectile_diameter_mm > 0.0) || !std::isfinite(spec.projectile_diameter_mm)) {
        fail("projectile diameter must be a positive number");
    }
    if (spec.rings.size() != 10) {
        fail("exactly 10 rings (values 10..1) are required");
    }
    std::sort(spec.rings.begin(), spec.rings.end(),
              [](const RingSpec& a, const RingSpec& b) { return a.value > b.value; });
    for (std::size_t i = 0; i < spec.rings.size(); ++i) {
        const int expected = 10 - static_cast<int>(i);
        if (spec.rings[i].value != expected) {
            fail("ring values must be 10..1 exactly once each");
        }
        if (!(spec.rings[i].diameter_mm > 0.0) || !std::isfinite(spec.rings[i].diameter_mm)) {
            fail("ring " + std::to_string(expected) + " diameter must be positive");
        }
        if (i > 0 && !(spec.rings[i].diameter_mm > spec.rings[i - 1].diameter_mm)) {
            fail("ring " + std::to_string(expected) + " must be larger than ring " +
                 std::to_string(expected + 1));
        }
    }
    if (spec.max_decimal_tenths < 100 || spec.max_decimal_tenths > 109) {
        fail("max decimal value must be between 10.0 and 10.9");
    }
    if (!(spec.inner_ten.diameter_mm > 0.0)) {
        fail("inner ten diameter must be positive");
    }
    if (spec.inner_ten.method == InnerTenMethod::CoverDot &&
        !(spec.inner_ten.diameter_mm < spec.projectile_diameter_mm)) {
        fail("a dot larger than the projectile can never be covered");
    }
    // Decimal tenths inside the 10 ring are ten equal zones from the centre to the
    // 10 ring's scoring radius. ISSF targets make that span equal to the width of the
    // other rings; anything else would need a rule we have not verified, so refuse it.
    const double ten_span = spec.rings[0].diameter_mm / 2.0 + spec.projectile_diameter_mm / 2.0;
    const double ring_width = (spec.rings[1].diameter_mm - spec.rings[0].diameter_mm) / 2.0;
    if (std::abs(ten_span - ring_width) > 1e-6) {
        fail("unsupported geometry: 10-ring scoring radius (" + std::to_string(ten_span) +
             " mm) differs from ring width (" + std::to_string(ring_width) + " mm)");
    }
    return spec;
}

double scoring_radius_mm(const TargetSpec& spec, int ring_value) {
    for (const RingSpec& ring : spec.rings) {
        if (ring.value == ring_value) {
            return ring.diameter_mm / 2.0 + spec.projectile_diameter_mm / 2.0;
        }
    }
    throw std::out_of_range("no ring with value " + std::to_string(ring_value));
}

}  // namespace est::scoring
