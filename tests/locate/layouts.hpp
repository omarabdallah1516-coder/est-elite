#pragma once

#include "est/locate/geometry.hpp"

namespace est::test {

/// 4 sensors on the corners of a square, half-size `half_mm`, zero delays.
inline locate::SensorLayout square_layout(double half_mm = 100.0) {
    return {{{-half_mm, half_mm}, {half_mm, half_mm}, {half_mm, -half_mm}, {-half_mm, -half_mm}},
            {0.0, 0.0, 0.0, 0.0}};
}

}  // namespace est::test
