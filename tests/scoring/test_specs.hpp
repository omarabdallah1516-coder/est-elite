#pragma once

#include "est/rules/rule_set.hpp"

namespace est::test {

inline const scoring::TargetSpec& pistol() {
    return rules::find_builtin("ISSF_10M_AIR_PISTOL", "2023.3").target;
}

inline const scoring::TargetSpec& rifle() {
    return rules::find_builtin("ISSF_10M_AIR_RIFLE", "2023.3").target;
}

}  // namespace est::test
