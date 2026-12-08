#pragma once

#include <stdexcept>
#include <string>
#include <string_view>
#include <vector>

namespace est::scoring {

enum class Discipline { AirPistol10m, AirRifle10m };

/// Stable identifiers, matching the database CHECK constraints.
[[nodiscard]] std::string_view to_string(Discipline discipline) noexcept;

/// One printed scoring ring: its value (1..10) and outer diameter in mm.
struct RingSpec {
    int value = 0;
    double diameter_mm = 0.0;
};

enum class InnerTenMethod {
    /// Inner ten when the projectile touches or breaks a printed inner-ten ring
    /// (air pistol: 5.0 mm ring).
    TouchRing,
    /// Inner ten when the projectile completely covers a printed dot
    /// (air rifle: the 10 dot must be shot out).
    CoverDot,
};

struct InnerTenSpec {
    InnerTenMethod method = InnerTenMethod::TouchRing;
    double diameter_mm = 0.0;
};

/// Complete, validated geometry and scoring parameters for one target type.
/// Built by est::rules from a versioned, cited rule-set file; never hard-coded in callers.
struct TargetSpec {
    std::string code;     ///< e.g. "ISSF_10M_AIR_PISTOL"
    std::string version;  ///< e.g. "2023.1"
    Discipline discipline = Discipline::AirPistol10m;
    bool verified = false;  ///< false while any value is still marked to-verify
    std::vector<std::string> citations;
    std::vector<RingSpec> rings;  ///< exactly rings 10..1, any order on input
    double projectile_diameter_mm = 0.0;
    InnerTenSpec inner_ten;
    int max_decimal_tenths = 109;  ///< highest decimal value (10.9)
    double black_diameter_mm = 0.0;
};

class TargetSpecError : public std::invalid_argument {
public:
    using std::invalid_argument::invalid_argument;
};

/// Checks a spec for completeness and internal consistency and returns it with rings
/// sorted from 10 down to 1. Throws TargetSpecError describing the first problem.
[[nodiscard]] TargetSpec validated(TargetSpec spec);

/// Radius in mm (target centre to projectile centre) at which a projectile still
/// touches ring `value`'s outer edge: ring radius plus projectile radius.
[[nodiscard]] double scoring_radius_mm(const TargetSpec& spec, int ring_value);

}  // namespace est::scoring
