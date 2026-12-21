#pragma once

#include "ai/model.hpp"
#include "f_pc/f_pc_name.h"

namespace remaster::ai::profiles {

inline constexpr CapabilityProfile kBokoblin{
    .profileName = fpcNm_E_OC_e,
    .engageRange = 1300.0f,
    .attackRangeMin = 200.0f,
    .attackRangeMax = 400.0f,
    .flankPreferredRange = 430.0f,
    .supportPreferredRange = 560.0f,
    .commitTicks = 18,
    .reservationDurationTicks = 45,
    .attackCooldownTicks = 35,
    .canFlank = true,
    .canGuard = false,
    .canPunishHeal = true,
    .basePriority = 10,
};

inline constexpr CapabilityProfile kLizalfos{
    .profileName = fpcNm_E_DN_e,
    .engageRange = 1550.0f,
    .attackRangeMin = 170.0f,
    .attackRangeMax = 480.0f,
    .flankPreferredRange = 470.0f,
    .supportPreferredRange = 620.0f,
    .commitTicks = 16,
    .reservationDurationTicks = 45,
    .attackCooldownTicks = 30,
    .canFlank = true,
    .canGuard = true,
    .canPunishHeal = true,
    .basePriority = 20,
};

inline constexpr CapabilityProfile kDynalfos{
    .profileName = fpcNm_E_MF_e,
    .engageRange = 1650.0f,
    .attackRangeMin = 180.0f,
    .attackRangeMax = 520.0f,
    .flankPreferredRange = 500.0f,
    .supportPreferredRange = 660.0f,
    .commitTicks = 18,
    .reservationDurationTicks = 50,
    .attackCooldownTicks = 32,
    .canFlank = true,
    .canGuard = true,
    .canPunishHeal = true,
    .basePriority = 25,
};

inline constexpr CapabilityProfile kDarknut{
    .profileName = fpcNm_B_TN_e,
    .engageRange = 1800.0f,
    .attackRangeMin = 110.0f,
    .attackRangeMax = 620.0f,  // Covers Unarmored Darknut's 450..700 gap-closing lunge (initChaseL(8))
    .flankPreferredRange = 460.0f,
    .supportPreferredRange = 600.0f,
    .commitTicks = 20,
    .reservationDurationTicks = 55,
    .attackCooldownTicks = 28,
    .canFlank = true,
    .canGuard = true,
    .canPunishHeal = true,
    .basePriority = 40,
};

inline constexpr CapabilityProfile kStalfos{
    .profileName = fpcNm_E_SF_e,
    .engageRange = 1550.0f,
    .attackRangeMin = 140.0f,
    .attackRangeMax = 420.0f,
    .flankPreferredRange = 440.0f,
    .supportPreferredRange = 580.0f,
    .commitTicks = 16,
    .reservationDurationTicks = 45,
    .attackCooldownTicks = 30,
    .canFlank = true,
    .canGuard = true,
    .canPunishHeal = true,
    .basePriority = 22,
};

inline constexpr CapabilityProfile kChilfos{
    .profileName = fpcNm_E_KK_e,
    .engageRange = 1750.0f,
    .attackRangeMin = 180.0f,
    .attackRangeMax = 1500.0f,  // Matches native spear_throw_range (1500) & direct_attack_range (900)
    .flankPreferredRange = 520.0f,
    .supportPreferredRange = 700.0f,
    .commitTicks = 18,
    .reservationDurationTicks = 48,
    .attackCooldownTicks = 32,
    .canFlank = false,
    .canGuard = true,
    .canPunishHeal = true,
    .basePriority = 26,
};

inline constexpr CapabilityProfile kAeralfos{
    .profileName = fpcNm_B_GG_e,
    .engageRange = 2000.0f,
    .attackRangeMin = 180.0f,
    .attackRangeMax = 900.0f,
    .flankPreferredRange = 600.0f,
    .supportPreferredRange = 780.0f,
    .commitTicks = 20,
    .reservationDurationTicks = 55,
    .attackCooldownTicks = 35,
    .canFlank = false,
    .canGuard = true,
    .canPunishHeal = true,
    .basePriority = 30,
};

inline constexpr CapabilityProfile kRedead{
    .profileName = fpcNm_E_GI_e,
    .engageRange = 1500.0f,
    .attackRangeMin = 140.0f,
    .attackRangeMax = 620.0f,
    .flankPreferredRange = 450.0f,
    .supportPreferredRange = 580.0f,
    .commitTicks = 22,
    .reservationDurationTicks = 55,
    .attackCooldownTicks = 38,
    .canFlank = false,
    .canGuard = false,
    .canPunishHeal = true,
    .basePriority = 34,
};

inline const CapabilityProfile* profile_for(int profileName) {
    switch (profileName) {
    case fpcNm_E_OC_e:
        return &kBokoblin;
    case fpcNm_E_DN_e:
        return &kLizalfos;
    case fpcNm_E_MF_e:
        return &kDynalfos;
    case fpcNm_B_TN_e:
        return &kDarknut;
    case fpcNm_E_SF_e:
        return &kStalfos;
    case fpcNm_E_KK_e:
        return &kChilfos;
    case fpcNm_B_GG_e:
        return &kAeralfos;
    case fpcNm_E_GI_e:
        return &kRedead;
    default:
        return nullptr;
    }
}

}  // namespace remaster::ai::profiles
