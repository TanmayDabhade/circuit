#include "aircraft/stores.h"

#include "simulation/environment_state.h"

#include <algorithm>
#include <cmath>
#include <format>
#include <glm/trigonometric.hpp>
#include <numbers>

namespace circuit::aircraft {
namespace {

constexpr double kKgPerLb = 0.45359237;
constexpr double kKgPerGallon = 6.7 * kKgPerLb; ///< JP-8.

/// Measured on the 3D model; docs/reference/F16C_STORES.md.
constexpr std::array<StationPlace, 12> kF16Stations{{
    {"1", 5.05, {-4.968, 0.18, 2.45}, Mounting::kWingTip},
    {"2", 3.72, {-3.72, -0.272, 1.95}},
    {"3", 2.62, {-2.62, -0.312, 1.05}},
    {"4", 1.70, {-1.70, -0.172, 0.45}},
    {"5", 0.0, {0.0, -0.66, 2.05}},
    {"6", -1.70, {1.70, -0.172, 0.45}},
    {"7", -2.62, {2.62, -0.312, 1.05}},
    {"8", -3.72, {3.72, -0.272, 1.95}},
    {"9", -5.05, {4.968, 0.18, 2.45}, Mounting::kWingTip},
    {"5L", 0.78, {-0.70, -0.42, -1.75}},
    {"5R", -0.78, {0.70, -0.42, -1.75}},
    {"CFT", 0.0, {}, Mounting::kSkin},
}};

/// The F-22A: a bay in each side, the two halves of the main bay with an outer place each, and four pylons.
/// Places are estimates inside the bays of the 3D model; docs/reference/F22A.md.
enum class RaptorStation : std::uint8_t { kLS, kL1, kL2, kR2, kR1, kRS, kP1, kP2, kP3, kP4 };
constexpr std::array<StationPlace, 10> kF22Stations{{
    {"LS", 1.30, {-1.32, -0.13, -2.57}, Mounting::kBay},
    {"L1", 0.80, {-0.80, -0.50, -2.30}, Mounting::kBay},
    {"L2", 0.35, {-0.35, -0.50, -2.30}, Mounting::kBay},
    {"R2", -0.35, {0.35, -0.50, -2.30}, Mounting::kBay},
    {"R1", -0.80, {0.80, -0.50, -2.30}, Mounting::kBay},
    {"RS", -1.30, {1.32, -0.13, -2.57}, Mounting::kBay},
    {"P1", 4.42, {-4.42, -0.62, 1.55}, Mounting::kPylon, 0.42},
    {"P2", 3.12, {-3.12, -0.56, 0.75}, Mounting::kPylon, 0.40},
    {"P3", -3.12, {3.12, -0.56, 0.75}, Mounting::kPylon, 0.40},
    {"P4", -4.42, {4.42, -0.62, 1.55}, Mounting::kPylon, 0.42},
}};

/// The F/A-18C: both wing tips, two pylons under each wing, both sides of the fuselage and its middle.
constexpr std::array<StationPlace, 9> kF18Stations{{
    {"1", 5.80, {-5.72, 0.30, 1.10}, Mounting::kWingTip},
    {"2", 3.40, {-3.40, -0.08, 0.75}, Mounting::kPylon, 0.50, -0.38},
    {"3", 2.24, {-2.24, -0.03, 0.35}, Mounting::kPylon, 0.50, -0.44},
    {"4", 1.21, {-1.21, -0.35, 2.50}, Mounting::kSide},
    {"5", 0.0, {0.0, -0.80, 0.30}, Mounting::kPylon, 0.28},
    {"6", -1.21, {1.21, -0.35, 2.50}, Mounting::kSide},
    {"7", -2.24, {2.24, -0.03, 0.35}, Mounting::kPylon, 0.50, -0.44},
    {"8", -3.40, {3.40, -0.08, 0.75}, Mounting::kPylon, 0.50, -0.38},
    {"9", -5.80, {5.72, 0.30, 1.10}, Mounting::kWingTip},
}};

/// The F-35A: an outer and an inner place in each half of the weapon bay, and three pylons under each wing.
/// Stations as on the aircraft; 6, the gun pod, is for those without a gun inside. Places are estimates:
/// docs/reference/F35A.md.
enum class LightningStation : std::uint8_t { k1, k2, k3, k4, k5, k7, k8, k9, k10, k11 };
constexpr std::array<StationPlace, 10> kF35Stations{{
    {"1", 4.35, {-4.35, -0.22, 1.20}, Mounting::kPylon, 0.26, -0.80},
    {"2", 3.45, {-3.45, -0.36, 0.90}, Mounting::kPylon, 0.42, -1.05},
    {"3", 2.55, {-2.55, -0.36, 0.60}, Mounting::kPylon, 0.42, -1.30},
    {"4", 0.77, {-0.77, -0.33, -0.86}, Mounting::kBay},
    {"5", 0.34, {-0.34, -0.55, -0.86}, Mounting::kBay},
    {"7", -0.34, {0.34, -0.55, -0.86}, Mounting::kBay},
    {"8", -0.77, {0.77, -0.33, -0.86}, Mounting::kBay},
    {"9", -2.55, {2.55, -0.36, 0.60}, Mounting::kPylon, 0.42, -1.30},
    {"10", -3.45, {3.45, -0.36, 0.90}, Mounting::kPylon, 0.42, -1.05},
    {"11", -4.35, {4.35, -0.22, 1.20}, Mounting::kPylon, 0.26, -0.80},
}};

/// The F-15E: a pylon under each wing with a rail on both of its sides, a row along each conformal tank, a
/// pod under each air inlet, and the middle. Places are estimates: docs/reference/F15E.md.
enum class EagleStation : std::uint8_t { k2A, k2, k2B, kLct, kTargetPod, k5, kNavPod, kRct, k8A, k8, k8B };
constexpr std::array<StationPlace, 11> kF15Stations{{
    {"2A", 3.33, {-3.33, 0.15, 0.95}},
    {"2", 3.03, {-3.03, -0.10, 1.10}},
    {"2B", 2.73, {-2.73, 0.15, 0.95}},
    {"LCT", 1.95, {-1.95, -0.45, 1.15}, Mounting::kRow},
    {"TGP", 1.17, {-1.17, -0.56, -2.30}},
    {"5", 0.0, {0.0, -0.74, 0.35}, Mounting::kPylon, 0.24},
    {"NAV", -1.17, {1.17, -0.56, -2.30}},
    {"RCT", -1.95, {1.95, -0.45, 1.15}, Mounting::kRow},
    {"8A", -2.73, {2.73, 0.15, 0.95}},
    {"8", -3.03, {3.03, -0.10, 1.10}},
    {"8B", -3.33, {3.33, 0.15, 0.95}},
}};

/// Frontal area times a drag coefficient for body and fins.
constexpr double drag_area(double diameter_m, double coefficient) {
    return std::numbers::pi / 4.0 * diameter_m * diameter_m * coefficient;
}

constexpr std::array<StoreType, 28> kTypes{{
    {"AIM-9M", "Sidewinder, short range", StoreRole::kAirToAir, Guidance::kInfrared, 190 * kKgPerLb, 0.0,
     drag_area(0.127, 0.6)},
    {"AIM-9X", "Sidewinder, high off-boresight", StoreRole::kAirToAir, Guidance::kInfrared, 186 * kKgPerLb,
     0.0, drag_area(0.127, 0.5)},
    {"AIM-120C", "AMRAAM, beyond visual range", StoreRole::kAirToAir, Guidance::kRadar, 356 * kKgPerLb, 0.0,
     drag_area(0.178, 0.4)},
    {"GBU-12", "Paveway II, 500 lb class", StoreRole::kAirToGround, Guidance::kLaser, 510 * kKgPerLb, 0.0,
     drag_area(0.273, 0.45)},
    {"GBU-24", "Paveway III, 2,000 lb class", StoreRole::kAirToGround, Guidance::kLaser, 2315 * kKgPerLb, 0.0,
     drag_area(0.457, 0.35)},
    {"GBU-31", "JDAM, 2,000 lb class", StoreRole::kAirToGround, Guidance::kSatellite, 2036 * kKgPerLb, 0.0,
     drag_area(0.457, 0.30)},
    {"GBU-38", "JDAM, 500 lb class", StoreRole::kAirToGround, Guidance::kSatellite, 558 * kKgPerLb, 0.0,
     drag_area(0.273, 0.35)},
    {"GBU-54", "Laser JDAM, 500 lb class", StoreRole::kAirToGround, Guidance::kLaserSatellite, 580 * kKgPerLb,
     0.0, drag_area(0.273, 0.38)},
    {"MK-82", "General purpose, 500 lb class", StoreRole::kAirToGround, Guidance::kNone, 500 * kKgPerLb, 0.0,
     drag_area(0.273, 0.30)},
    {"AGM-65D", "Maverick, imaging infrared", StoreRole::kAirToGround, Guidance::kInfrared, 485 * kKgPerLb,
     0.0, drag_area(0.305, 0.45)},
    {"AGM-88C", "HARM, against radars", StoreRole::kAirToGround, Guidance::kAntiRadiation, 800 * kKgPerLb,
     0.0, drag_area(0.254, 0.45)},
    {"TANK 370", "External tank, 370 gal", StoreRole::kFuel, Guidance::kNone, 185.0, 370 * kKgPerGallon,
     drag_area(0.67, 0.24)},
    {"TANK 300", "Centreline tank, 300 gal", StoreRole::kFuel, Guidance::kNone, 150.0, 300 * kKgPerGallon,
     drag_area(0.60, 0.24)},
    {"CFT", "Conformal tanks, 450 gal the pair", StoreRole::kFuel, Guidance::kNone, 900 * kKgPerLb,
     450 * kKgPerGallon, 0.012},
    {"ALQ-184", "Jamming pod", StoreRole::kPod, Guidance::kNone, 288.0, 0.0, drag_area(0.33, 0.4)},
    {"AN/AAQ-33", "Sniper targeting pod", StoreRole::kPod, Guidance::kLaser, 446 * kKgPerLb, 0.0,
     drag_area(0.30, 0.35)},
    {"AN/AAQ-28", "LITENING targeting pod", StoreRole::kPod, Guidance::kLaser, 440 * kKgPerLb, 0.0,
     drag_area(0.406, 0.25)},
    {"AN/ASQ-213", "HARM targeting system", StoreRole::kPod, Guidance::kAntiRadiation, 90 * kKgPerLb, 0.0,
     drag_area(0.20, 0.35)},
    {"GBU-32", "JDAM, 1,000 lb class", StoreRole::kAirToGround, Guidance::kSatellite, 1013 * kKgPerLb, 0.0,
     drag_area(0.357, 0.32)},
    {"GBU-39", "Small diameter bomb, 250 lb class", StoreRole::kAirToGround, Guidance::kSatellite,
     285 * kKgPerLb, 0.0, drag_area(0.19, 0.35)},
    {"TANK 600", "External tank, 600 gal", StoreRole::kFuel, Guidance::kNone, 200.0, 600 * kKgPerGallon,
     drag_area(0.80, 0.24)},
    {"AIM-7M", "Sparrow, medium range", StoreRole::kAirToAir, Guidance::kRadar, 510 * kKgPerLb, 0.0,
     drag_area(0.203, 0.55)},
    {"AGM-84D", "Harpoon, against ships", StoreRole::kAirToGround, Guidance::kRadar, 1200 * kKgPerLb, 0.0,
     drag_area(0.343, 0.35)},
    {"AGM-154A", "JSOW, gliding bomb", StoreRole::kAirToGround, Guidance::kSatellite, 1065 * kKgPerLb, 0.0,
     drag_area(0.40, 0.30)},
    {"TANK 330", "External tank, 330 gal", StoreRole::kFuel, Guidance::kNone, 135.0, 330 * kKgPerGallon,
     drag_area(0.72, 0.24)},
    {"AN/ASQ-228", "ATFLIR targeting pod", StoreRole::kPod, Guidance::kLaser, 420 * kKgPerLb, 0.0,
     drag_area(0.33, 0.35)},
    {"AN/AAQ-14", "LANTIRN targeting pod", StoreRole::kPod, Guidance::kLaser, 530 * kKgPerLb, 0.0,
     drag_area(0.38, 0.35)},
    {"AN/AAQ-13", "LANTIRN navigation pod", StoreRole::kPod, Guidance::kNone, 451.1 * kKgPerLb, 0.0,
     drag_area(0.31, 0.35)},
}};

constexpr const StoreType* type(std::string_view name) {
    return &*std::ranges::find(kTypes, name, &StoreType::name);
}

template <typename Name> constexpr unsigned on(std::initializer_list<Name> stations) {
    unsigned bits = 0;
    for (const Name station : stations) {
        bits |= 1U << static_cast<unsigned>(station);
    }
    return bits;
}
using enum Station;
constexpr unsigned kMissile = on({k1, k2, k3, k7, k8, k9});
constexpr unsigned kHeavy = on({k3, k4, k6, k7});
constexpr unsigned kOuter = on({k3, k7});
constexpr double kTerKg = 93 * kKgPerLb;
constexpr double kTerDrag = 0.030;

constexpr std::array<StoreFit, 23> kF16Fits{{
    {"-", nullptr, 0, "", 0.0, 0.0, on({k1, k2, k3, k4, k5, k6, k7, k8, k9, k5L, k5R, kShoulders})},
    {"AIM-9M", type("AIM-9M"), 1, "", 0.0, 0.0, kMissile},
    {"AIM-9X", type("AIM-9X"), 1, "", 0.0, 0.0, kMissile},
    {"AIM-120C", type("AIM-120C"), 1, "", 0.0, 0.0, kMissile},
    {"2xAIM-9X", type("AIM-9X"), 2, "TWIN RAIL", 60.0, 0.012, kOuter,
     "TWIN AIM-9 RAILS ARE NOT FIELDED ON THE F-16"},
    {"GBU-12", type("GBU-12"), 1, "", 0.0, 0.0, kHeavy},
    {"2xGBU-12", type("GBU-12"), 2, "TER-9/A", kTerKg, kTerDrag, kOuter},
    {"GBU-24", type("GBU-24"), 1, "", 0.0, 0.0, kHeavy},
    {"GBU-31", type("GBU-31"), 1, "", 0.0, 0.0, kHeavy},
    {"GBU-38", type("GBU-38"), 1, "", 0.0, 0.0, kHeavy},
    {"2xGBU-38", type("GBU-38"), 2, "BRU-57", 265 * kKgPerLb, 0.020, kOuter},
    {"GBU-54", type("GBU-54"), 1, "", 0.0, 0.0, kHeavy},
    {"MK-82", type("MK-82"), 1, "", 0.0, 0.0, kHeavy},
    {"3xMK-82", type("MK-82"), 3, "TER-9/A", kTerKg, kTerDrag, kHeavy},
    {"AGM-65D", type("AGM-65D"), 1, "LAU-117", 135 * kKgPerLb, 0.010, kOuter},
    {"AGM-88C", type("AGM-88C"), 1, "LAU-118", 120 * kKgPerLb, 0.008, kOuter},
    {"TANK370", type("TANK 370"), 1, "", 0.0, 0.0, on({k4, k6})},
    {"TANK300", type("TANK 300"), 1, "", 0.0, 0.0, on({k5})},
    {"ALQ-184", type("ALQ-184"), 1, "", 0.0, 0.0, on({k5})},
    {"SNIPER", type("AN/AAQ-33"), 1, "", 0.0, 0.0, on({k5R})},
    {"LITENING", type("AN/AAQ-28"), 1, "", 0.0, 0.0, on({k5R})},
    {"HTS", type("AN/ASQ-213"), 1, "", 0.0, 0.0, on({k5L})},
    {"CFT", type("CFT"), 1, "", 0.0, 0.0, on({kShoulders})},
}};

using Raptor = RaptorStation;
constexpr unsigned kSideBays = on({Raptor::kLS, Raptor::kRS});
constexpr unsigned kMainOuter = on({Raptor::kL1, Raptor::kR1});
constexpr unsigned kMainInner = on({Raptor::kL2, Raptor::kR2});
constexpr unsigned kRaptorPylons = on({Raptor::kP1, Raptor::kP2, Raptor::kP3, Raptor::kP4});
constexpr std::array<StoreFit, 9> kF22Fits{{
    {"-", nullptr, 0, "", 0.0, 0.0, kSideBays | kMainOuter | kMainInner | kRaptorPylons},
    {"AIM-9M", type("AIM-9M"), 1, "", 0.0, 0.0, kSideBays},
    {"AIM-9X", type("AIM-9X"), 1, "", 0.0, 0.0, kSideBays},
    {"AIM-120C", type("AIM-120C"), 1, "", 0.0, 0.0, kMainOuter},
    {"2xAIM-120C", type("AIM-120C"), 2, "", 0.0, 0.0, kMainInner},
    {"GBU-32", type("GBU-32"), 1, "", 0.0, 0.0, kMainInner},
    {"4xGBU-39", type("GBU-39"), 4, "BRU-61", 320 * kKgPerLb, 0.0, kMainInner},
    {"P-2xAIM-120C", type("AIM-120C"), 2, "LAU-128", 100.0, 0.030, on({Raptor::kP1, Raptor::kP4})},
    {"TANK600", type("TANK 600"), 1, "", 100.0, 0.020, kRaptorPylons},
}};

// Pylons of the F-35A come off with their stores. Estimated.
constexpr double kLightPylonKg = 60.0;
constexpr double kLightPylonDragM2 = 0.008;
constexpr double kHeavyPylonKg = 120.0;
constexpr double kHeavyPylonDragM2 = 0.012;

constexpr unsigned kHornetTips = on({k1, k9});
constexpr unsigned kHornetOuter = on({k2, k8});
constexpr unsigned kHornetPylons = on({k2, k3, k7, k8});
constexpr unsigned kHornetSides = on({k4, k6});
constexpr double kTwoLaunchersKg = 130.0;
constexpr double kTwinRackKg = 90.0;
constexpr std::array<StoreFit, 21> kF18Fits{{
    {"-", nullptr, 0, "", 0.0, 0.0, kHornetTips | kHornetPylons | kHornetSides | on({k5})},
    {"AIM-9M", type("AIM-9M"), 1, "", 0.0, 0.0, kHornetTips},
    {"AIM-9X", type("AIM-9X"), 1, "", 0.0, 0.0, kHornetTips},
    {"2xAIM-9X", type("AIM-9X"), 2, "LAU-115", kTwoLaunchersKg, 0.025, kHornetOuter},
    {"AIM-7M", type("AIM-7M"), 1, "", 0.0, 0.0, kHornetOuter | kHornetSides},
    {"AIM-120C", type("AIM-120C"), 1, "", 0.0, 0.0, kHornetOuter | kHornetSides},
    {"2xAIM-120C", type("AIM-120C"), 2, "LAU-115", kTwoLaunchersKg, 0.025, kHornetOuter},
    {"GBU-12", type("GBU-12"), 1, "", 0.0, 0.0, kHornetPylons},
    {"2xGBU-12", type("GBU-12"), 2, "BRU-33", kTwinRackKg, 0.020, kHornetPylons},
    {"GBU-38", type("GBU-38"), 1, "", 0.0, 0.0, kHornetPylons},
    {"2xGBU-38", type("GBU-38"), 2, "BRU-55", kTwinRackKg, 0.020, kHornetPylons},
    {"GBU-32", type("GBU-32"), 1, "", 0.0, 0.0, kHornetPylons},
    {"GBU-31", type("GBU-31"), 1, "", 0.0, 0.0, kHornetPylons},
    {"2xMK-82", type("MK-82"), 2, "BRU-33", kTwinRackKg, 0.020, kHornetPylons},
    {"AGM-65D", type("AGM-65D"), 1, "LAU-117", 135 * kKgPerLb, 0.010, kHornetPylons},
    {"AGM-88C", type("AGM-88C"), 1, "LAU-118", 120 * kKgPerLb, 0.008, kHornetPylons},
    {"AGM-84D", type("AGM-84D"), 1, "", 0.0, 0.0, kHornetPylons},
    {"AGM-154A", type("AGM-154A"), 1, "", 0.0, 0.0, kHornetPylons},
    {"TANK330", type("TANK 330"), 1, "", 0.0, 0.0, on({k3, k5, k7})},
    {"ATFLIR", type("AN/ASQ-228"), 1, "", 0.0, 0.0, on({k4})},
    {"LITENING", type("AN/AAQ-28"), 1, "", 0.0, 0.0, on({k4})},
}};

using Lightning = LightningStation;
constexpr unsigned kLightningBombBays = on({Lightning::k4, Lightning::k8});
constexpr unsigned kLightningMissileBays = on({Lightning::k5, Lightning::k7});
constexpr unsigned kLightningTips = on({Lightning::k1, Lightning::k11});
constexpr unsigned kLightningPylons = on({Lightning::k2, Lightning::k3, Lightning::k9, Lightning::k10});
constexpr std::array<StoreFit, 9> kF35Fits{{
    {"-", nullptr, 0, "", 0.0, 0.0,
     kLightningBombBays | kLightningMissileBays | kLightningTips | kLightningPylons},
    {"AIM-120C", type("AIM-120C"), 1, "", 0.0, 0.0, kLightningBombBays | kLightningMissileBays},
    {"GBU-31", type("GBU-31"), 1, "", 0.0, 0.0, kLightningBombBays},
    {"GBU-12", type("GBU-12"), 1, "", 0.0, 0.0, kLightningBombBays},
    {"4xGBU-39", type("GBU-39"), 4, "BRU-61", 320 * kKgPerLb, 0.0, kLightningBombBays},
    {"AIM-9X", type("AIM-9X"), 1, "LAU-151", kLightPylonKg, kLightPylonDragM2, kLightningTips},
    {"P-GBU-31", type("GBU-31"), 1, "", kHeavyPylonKg, kHeavyPylonDragM2, kLightningPylons},
    {"P-GBU-12", type("GBU-12"), 1, "", kHeavyPylonKg, kHeavyPylonDragM2, kLightningPylons},
    {"P-2xGBU-12", type("GBU-12"), 2, "BRU-57", kHeavyPylonKg + kTwinRackKg, kHeavyPylonDragM2 + 0.020,
     on({Lightning::k3, Lightning::k9})},
}};

using Eagle = EagleStation;
constexpr unsigned kEagleRails = on({Eagle::k2A, Eagle::k2B, Eagle::k8A, Eagle::k8B});
constexpr unsigned kEaglePylons = on({Eagle::k2, Eagle::k8});
constexpr unsigned kEagleTanks = on({Eagle::kLct, Eagle::kRct});
constexpr unsigned kEagleMiddle = on({Eagle::k5});
constexpr unsigned kEagleHeavy = kEaglePylons | kEagleMiddle;
constexpr double kSmallBombRackKg = 320 * kKgPerLb;
constexpr std::array<StoreFit, 22> kF15Fits{{
    {"-", nullptr, 0, "", 0.0, 0.0,
     kEagleRails | kEagleHeavy | kEagleTanks | on({Eagle::kTargetPod, Eagle::kNavPod})},
    {"AIM-9M", type("AIM-9M"), 1, "", 0.0, 0.0, kEagleRails},
    {"AIM-9X", type("AIM-9X"), 1, "", 0.0, 0.0, kEagleRails},
    {"AIM-120C", type("AIM-120C"), 1, "", 0.0, 0.0, kEagleRails},
    {"2xAIM-120C", type("AIM-120C"), 2, "", 0.0, 0.0, kEagleTanks},
    {"2xAIM-7M", type("AIM-7M"), 2, "", 0.0, 0.0, kEagleTanks},
    {"TANK600", type("TANK 600"), 1, "", 0.0, 0.0, kEagleHeavy},
    {"GBU-12", type("GBU-12"), 1, "", 0.0, 0.0, kEagleHeavy},
    {"4xGBU-12", type("GBU-12"), 4, "", 0.0, 0.0, kEagleTanks},
    {"GBU-24", type("GBU-24"), 1, "", 0.0, 0.0, kEagleHeavy},
    {"GBU-31", type("GBU-31"), 1, "", 0.0, 0.0, kEagleHeavy},
    {"2xGBU-31", type("GBU-31"), 2, "", 0.0, 0.0, kEagleTanks},
    {"GBU-38", type("GBU-38"), 1, "", 0.0, 0.0, kEagleHeavy},
    {"3xGBU-38", type("GBU-38"), 3, "", 0.0, 0.0, kEagleTanks},
    {"3xGBU-54", type("GBU-54"), 3, "", 0.0, 0.0, kEagleTanks},
    {"6xMK-82", type("MK-82"), 6, "", 0.0, 0.0, kEagleTanks},
    {"4xGBU-39", type("GBU-39"), 4, "BRU-61", kSmallBombRackKg, 0.015, kEagleHeavy},
    {"8xGBU-39", type("GBU-39"), 8, "BRU-61", 2 * kSmallBombRackKg, 0.030, kEagleTanks},
    {"LANTIRN", type("AN/AAQ-14"), 1, "", 0.0, 0.0, on({Eagle::kTargetPod})},
    {"SNIPER", type("AN/AAQ-33"), 1, "", 0.0, 0.0, on({Eagle::kTargetPod})},
    {"LITENING", type("AN/AAQ-28"), 1, "", 0.0, 0.0, on({Eagle::kTargetPod})},
    {"NAVPOD", type("AN/AAQ-13"), 1, "", 0.0, 0.0, on({Eagle::kNavPod})},
}};

template <typename Name>
Loadout made(const Carriage& carriage, std::initializer_list<std::pair<Name, std::string_view>> choices) {
    Loadout loadout(carriage);
    for (const auto& [station, code] : choices) {
        loadout.set(static_cast<Station>(station), *std::ranges::find(carriage.fits, code, &StoreFit::code));
    }
    return loadout;
}

std::span<const LoadoutPreset> f16_presets();
std::span<const LoadoutPreset> f22_presets();
std::span<const LoadoutPreset> f18_presets();
std::span<const LoadoutPreset> f35_presets();
std::span<const LoadoutPreset> f15_presets();

constexpr std::array<Carriage, 5> kCarriages{{
    // Block 50, 42,300 lb.
    {"f16c", kF16Stations, kF16Fits, 19'187.0, k5R, on({k3, k4, k6, k7}), f16_presets, "3=2xGBU-12"},
    // 83,500 lb.
    {"f22a", kF22Stations, kF22Fits, 37'875.0, std::nullopt, 0, f22_presets, "L2=GBU-32"},
    // 51,900 lb.
    {"f18c", kF18Stations, kF18Fits, 23'541.0, k4, 0, f18_presets, "2=2xGBU-12"},
    // 70,000 lb. Its own sensor under the nose guides the bombs.
    {"f35a", kF35Stations, kF35Fits, 31'751.0, std::nullopt, 0, f35_presets, "4=GBU-31"},
    // 81,000 lb.
    {"f15e", kF15Stations, kF15Fits, 36'741.0, static_cast<Station>(EagleStation::kTargetPod), 0, f15_presets,
     "LCT=4xGBU-12"},
}};

std::span<const LoadoutPreset> f16_presets() {
    static const std::array<LoadoutPreset, 8> presets{{
        {"dca", "DCA", "Defensive counterair: long and short range missiles",
         made<Station>(kCarriages[0], {{k1, "AIM-120C"},
                                       {k2, "AIM-9X"},
                                       {k3, "AIM-120C"},
                                       {k7, "AIM-120C"},
                                       {k8, "AIM-9X"},
                                       {k9, "AIM-120C"}})},
        {"bags", "2-BAG CAP", "Combat air patrol with two wing tanks",
         made<Station>(kCarriages[0], {{k1, "AIM-120C"},
                                       {k2, "AIM-9X"},
                                       {k3, "AIM-120C"},
                                       {k4, "TANK370"},
                                       {k6, "TANK370"},
                                       {k7, "AIM-120C"},
                                       {k8, "AIM-9X"},
                                       {k9, "AIM-120C"}})},
        {"dogfight", "8X AIM-9X", "Close combat: eight Sidewinders and two wing tanks",
         made<Station>(kCarriages[0], {{k1, "AIM-9X"},
                                       {k2, "AIM-9X"},
                                       {k3, "2xAIM-9X"},
                                       {k4, "TANK370"},
                                       {k6, "TANK370"},
                                       {k7, "2xAIM-9X"},
                                       {k8, "AIM-9X"},
                                       {k9, "AIM-9X"}})},
        {"lgb", "LGB STRIKE", "Four laser-guided bombs with their targeting pod",
         made<Station>(kCarriages[0], {{k1, "AIM-120C"},
                                       {k2, "AIM-9X"},
                                       {k3, "2xGBU-12"},
                                       {k4, "TANK370"},
                                       {k5, "ALQ-184"},
                                       {k6, "TANK370"},
                                       {k7, "2xGBU-12"},
                                       {k8, "AIM-9X"},
                                       {k9, "AIM-120C"},
                                       {k5R, "SNIPER"}})},
        {"jdam", "JDAM STRIKE", "Two 2,000 lb satellite-guided bombs",
         made<Station>(kCarriages[0], {{k1, "AIM-120C"},
                                       {k2, "AIM-9X"},
                                       {k3, "GBU-31"},
                                       {k4, "TANK370"},
                                       {k5, "ALQ-184"},
                                       {k6, "TANK370"},
                                       {k7, "GBU-31"},
                                       {k8, "AIM-9X"},
                                       {k9, "AIM-120C"},
                                       {k5R, "SNIPER"}})},
        {"sead", "SEAD", "Suppression of air defences: HARM and its targeting system",
         made<Station>(kCarriages[0], {{k1, "AIM-120C"},
                                       {k2, "AIM-120C"},
                                       {k3, "AGM-88C"},
                                       {k4, "TANK370"},
                                       {k5, "ALQ-184"},
                                       {k6, "TANK370"},
                                       {k7, "AGM-88C"},
                                       {k8, "AIM-120C"},
                                       {k9, "AIM-120C"},
                                       {k5L, "HTS"},
                                       {k5R, "SNIPER"}})},
        {"cas", "CAS", "Close air support: Maverick, laser JDAM and conformal tanks",
         made<Station>(kCarriages[0], {{k1, "AIM-120C"},
                                       {k2, "AIM-9X"},
                                       {k3, "AGM-65D"},
                                       {k4, "GBU-54"},
                                       {k5, "TANK300"},
                                       {k6, "GBU-54"},
                                       {k7, "AGM-65D"},
                                       {k8, "AIM-9X"},
                                       {k9, "AIM-120C"},
                                       {k5R, "LITENING"},
                                       {kShoulders, "CFT"}})},
        {"clean", "CLEAN", "Nothing but fuel inside", Loadout(kCarriages[0])},
    }};
    return presets;
}

std::span<const LoadoutPreset> f22_presets() {
    const Carriage& f22 = kCarriages[1];
    static const std::array<LoadoutPreset, 5> presets{{
        {"air", "AIR SUPERIORITY", "Everything inside: six AMRAAM and two Sidewinders",
         made<Raptor>(f22, {{Raptor::kLS, "AIM-9X"},
                            {Raptor::kL1, "AIM-120C"},
                            {Raptor::kL2, "2xAIM-120C"},
                            {Raptor::kR2, "2xAIM-120C"},
                            {Raptor::kR1, "AIM-120C"},
                            {Raptor::kRS, "AIM-9X"}})},
        {"jdam", "JDAM STRIKE", "Two 1,000 lb satellite-guided bombs with four missiles",
         made<Raptor>(f22, {{Raptor::kLS, "AIM-9X"},
                            {Raptor::kL1, "AIM-120C"},
                            {Raptor::kL2, "GBU-32"},
                            {Raptor::kR2, "GBU-32"},
                            {Raptor::kR1, "AIM-120C"},
                            {Raptor::kRS, "AIM-9X"}})},
        {"sdb", "SMALL BOMBS", "Eight small diameter bombs with four missiles",
         made<Raptor>(f22, {{Raptor::kLS, "AIM-9X"},
                            {Raptor::kL1, "AIM-120C"},
                            {Raptor::kL2, "4xGBU-39"},
                            {Raptor::kR2, "4xGBU-39"},
                            {Raptor::kR1, "AIM-120C"},
                            {Raptor::kRS, "AIM-9X"}})},
        {"patrol", "LONG PATROL", "Two tanks and four more AMRAAM outside, seen by every radar",
         made<Raptor>(f22, {{Raptor::kLS, "AIM-9X"},
                            {Raptor::kL1, "AIM-120C"},
                            {Raptor::kL2, "2xAIM-120C"},
                            {Raptor::kR2, "2xAIM-120C"},
                            {Raptor::kR1, "AIM-120C"},
                            {Raptor::kRS, "AIM-9X"},
                            {Raptor::kP1, "P-2xAIM-120C"},
                            {Raptor::kP2, "TANK600"},
                            {Raptor::kP3, "TANK600"},
                            {Raptor::kP4, "P-2xAIM-120C"}})},
        {"clean", "CLEAN", "Nothing but fuel inside", Loadout(f22)},
    }};
    return presets;
}

std::span<const LoadoutPreset> f35_presets() {
    const Carriage& f35 = kCarriages[3];
    const auto inside = [&](std::string_view bomb) {
        return made<Lightning>(f35, {{Lightning::k4, bomb},
                                     {Lightning::k5, "AIM-120C"},
                                     {Lightning::k7, "AIM-120C"},
                                     {Lightning::k8, bomb}});
    };
    static const std::array<LoadoutPreset, 6> presets{{
        {"air", "AIR TO AIR", "Everything inside: four AMRAAM", inside("AIM-120C")},
        {"jdam", "JDAM STRIKE", "Two 2,000 lb satellite-guided bombs and two missiles", inside("GBU-31")},
        {"lgb", "LGB STRIKE", "Two laser-guided bombs and two missiles", inside("GBU-12")},
        {"sdb", "SMALL BOMBS", "Eight small diameter bombs and two missiles", inside("4xGBU-39")},
        {"beast", "BEAST MODE", "Six 2,000 lb bombs, four of them outside, seen by every radar",
         made<Lightning>(f35, {{Lightning::k1, "AIM-9X"},
                               {Lightning::k2, "P-GBU-31"},
                               {Lightning::k3, "P-GBU-31"},
                               {Lightning::k4, "GBU-31"},
                               {Lightning::k5, "AIM-120C"},
                               {Lightning::k7, "AIM-120C"},
                               {Lightning::k8, "GBU-31"},
                               {Lightning::k9, "P-GBU-31"},
                               {Lightning::k10, "P-GBU-31"},
                               {Lightning::k11, "AIM-9X"}})},
        {"clean", "CLEAN", "Nothing but fuel inside", Loadout(f35)},
    }};
    return presets;
}

std::span<const LoadoutPreset> f15_presets() {
    const Carriage& f15 = kCarriages[4];
    // Four missiles on the rails and two wing tanks, as for nearly every flight.
    const auto strike = [&](std::string_view bombs, std::string_view middle, std::string_view target_pod) {
        return made<Eagle>(f15, {{Eagle::k2A, "AIM-120C"},
                                 {Eagle::k2, "TANK600"},
                                 {Eagle::k2B, "AIM-9X"},
                                 {Eagle::kLct, bombs},
                                 {Eagle::kTargetPod, target_pod},
                                 {Eagle::k5, middle},
                                 {Eagle::kNavPod, "NAVPOD"},
                                 {Eagle::kRct, bombs},
                                 {Eagle::k8A, "AIM-9X"},
                                 {Eagle::k8, "TANK600"},
                                 {Eagle::k8B, "AIM-120C"}});
    };
    static const std::array<LoadoutPreset, 8> presets{{
        {"air", "AIR TO AIR", "Six AMRAAM, two Sidewinders and two wing tanks",
         strike("2xAIM-120C", "-", "SNIPER")},
        {"lgb", "LGB STRIKE", "Nine laser-guided bombs with their targeting pod",
         strike("4xGBU-12", "GBU-12", "LANTIRN")},
        {"jdam", "JDAM STRIKE", "Four 2,000 lb satellite-guided bombs", strike("2xGBU-31", "-", "SNIPER")},
        {"sdb", "SMALL BOMBS", "Twenty small diameter bombs", strike("8xGBU-39", "4xGBU-39", "SNIPER")},
        {"cas", "CLOSE SUPPORT", "Six laser JDAM, bombs that follow a moving target",
         strike("3xGBU-54", "-", "SNIPER")},
        {"iron", "IRON BOMBS", "Twelve Mk 82, no guidance", strike("6xMK-82", "-", "LANTIRN")},
        {"ferry", "FERRY", "Three tanks to go far",
         made<Eagle>(f15, {{Eagle::k2, "TANK600"}, {Eagle::k5, "TANK600"}, {Eagle::k8, "TANK600"}})},
        {"clean", "CLEAN", "Nothing but fuel inside", Loadout(f15)},
    }};
    return presets;
}

std::span<const LoadoutPreset> f18_presets() {
    const Carriage& f18 = kCarriages[2];
    static const std::array<LoadoutPreset, 8> presets{{
        {"cap", "FLEET DEFENCE", "Combat air patrol: six AMRAAM, two Sidewinders and a tank",
         made<Station>(f18, {{k1, "AIM-9X"},
                             {k2, "2xAIM-120C"},
                             {k4, "AIM-120C"},
                             {k5, "TANK330"},
                             {k6, "AIM-120C"},
                             {k8, "2xAIM-120C"},
                             {k9, "AIM-9X"}})},
        {"lgb", "LGB STRIKE", "Four laser-guided bombs, their targeting pod and two tanks",
         made<Station>(f18, {{k1, "AIM-9X"},
                             {k2, "2xGBU-12"},
                             {k4, "ATFLIR"},
                             {k5, "TANK330"},
                             {k6, "AIM-120C"},
                             {k7, "TANK330"},
                             {k8, "2xGBU-12"},
                             {k9, "AIM-9X"}})},
        {"jdam", "JDAM STRIKE", "Two 2,000 lb satellite-guided bombs and two tanks",
         made<Station>(f18, {{k1, "AIM-9X"},
                             {k2, "GBU-31"},
                             {k4, "ATFLIR"},
                             {k5, "TANK330"},
                             {k6, "AIM-120C"},
                             {k7, "TANK330"},
                             {k8, "GBU-31"},
                             {k9, "AIM-9X"}})},
        {"ship", "ANTI-SHIP", "Two Harpoons against ships",
         made<Station>(f18, {{k1, "AIM-9X"},
                             {k2, "AGM-84D"},
                             {k4, "AIM-120C"},
                             {k5, "TANK330"},
                             {k6, "AIM-120C"},
                             {k8, "AGM-84D"},
                             {k9, "AIM-9X"}})},
        {"sead", "SEAD", "Suppression of air defences: two HARM and two gliding bombs",
         made<Station>(f18, {{k1, "AIM-9X"},
                             {k2, "AGM-88C"},
                             {k3, "AGM-154A"},
                             {k4, "AIM-120C"},
                             {k5, "TANK330"},
                             {k6, "AIM-120C"},
                             {k7, "AGM-154A"},
                             {k8, "AGM-88C"},
                             {k9, "AIM-9X"}})},
        {"cas", "CAS", "Close air support: Maverick, laser and satellite-guided bombs",
         made<Station>(f18, {{k1, "AIM-9X"},
                             {k2, "AGM-65D"},
                             {k3, "2xGBU-12"},
                             {k4, "LITENING"},
                             {k5, "TANK330"},
                             {k6, "AIM-120C"},
                             {k7, "2xGBU-38"},
                             {k8, "AGM-65D"},
                             {k9, "AIM-9X"}})},
        {"sparrow", "1991", "As in Desert Storm: Sparrow, Sidewinder and four 500 lb bombs",
         made<Station>(f18, {{k1, "AIM-9M"},
                             {k2, "2xMK-82"},
                             {k3, "TANK330"},
                             {k4, "AIM-7M"},
                             {k6, "AIM-7M"},
                             {k7, "TANK330"},
                             {k8, "2xMK-82"},
                             {k9, "AIM-9M"}})},
        {"clean", "CLEAN", "Nothing but fuel inside", Loadout(f18)},
    }};
    return presets;
}

} // namespace

const Carriage& carriage_of(std::string_view aircraft_id) {
    const auto found = std::ranges::find(kCarriages, aircraft_id, &Carriage::aircraft_id);
    return found == kCarriages.end() ? kCarriages.front() : *found;
}

std::span<const LoadoutPreset> loadout_presets(const Carriage& carriage) {
    return carriage.presets();
}

void Loadout::set(Station station, const StoreFit& fit) {
    if ((fit.stations & on({station})) != 0) {
        const auto found = std::ranges::find(carriage_->fits, fit.code, &StoreFit::code);
        if (found != carriage_->fits.end()) {
            released_.at(static_cast<std::size_t>(station)) = 0;
            fits_.at(static_cast<std::size_t>(station)) =
                static_cast<std::size_t>(found - carriage_->fits.begin());
        }
    }
}

void Loadout::cycle(Station station, int direction) {
    const std::span<const StoreFit> fits = carriage_->fits;
    released_.at(static_cast<std::size_t>(station)) = 0;
    std::size_t& fit = fits_.at(static_cast<std::size_t>(station));
    do {
        fit = (fit + (direction > 0 ? 1 : fits.size() - 1)) % fits.size();
    } while ((fits[fit].stations & on({station})) == 0);
}

bool Loadout::release_missile(Station station) {
    const auto* type = at(station).type;
    if (!type || type->role != StoreRole::kAirToAir || remaining(station) <= 0)
        return false;
    ++released_.at(static_cast<std::size_t>(station));
    return true;
}

bool Loadout::release_bomb(Station station) {
    const auto* type = at(station).type;
    if (!type || !type->guided_bomb() || remaining(station) <= 0)
        return false;
    ++released_.at(static_cast<std::size_t>(station));
    return true;
}

int Loadout::count(std::string_view type_name) const {
    int total = 0;
    for (std::size_t i = 0; i < station_count(); ++i) {
        const StoreFit& fit = carriage_->fits[fits_.at(i)];
        total += fit.type != nullptr && fit.type->name == type_name ? remaining(static_cast<Station>(i)) : 0;
    }
    return total;
}

double Loadout::mass_kg() const {
    double total = 0.0;
    for (std::size_t i = 0; i < station_count(); ++i) {
        const StoreFit& fit = carriage_->fits[fits_.at(i)];
        total += fit.type != nullptr
                     ? remaining(static_cast<Station>(i)) * fit.type->mass_kg + fit.rack_mass_kg
                     : 0.0;
    }
    return total;
}

double Loadout::fuel_kg() const {
    double total = 0.0;
    for (std::size_t i = 0; i < station_count(); ++i) {
        const StoreFit& fit = carriage_->fits[fits_.at(i)];
        total += fit.type != nullptr ? remaining(static_cast<Station>(i)) * fit.type->fuel_kg : 0.0;
    }
    return total;
}

double Loadout::drag_area_m2() const {
    double total = 0.0;
    for (std::size_t i = 0; i < station_count(); ++i) {
        const StoreFit& fit = carriage_->fits[fits_.at(i)];
        const bool outside = fit.type != nullptr && carriage_->stations[i].mounting != Mounting::kBay;
        total += outside ? remaining(static_cast<Station>(i)) * fit.type->drag_area_m2 + fit.rack_drag_area_m2
                         : 0.0;
    }
    return total;
}

double Loadout::left_heavy_n_m() const {
    double moment = 0.0;
    for (std::size_t i = 0; i < station_count(); ++i) {
        const StoreFit& fit = carriage_->fits[fits_.at(i)];
        if (fit.type != nullptr) {
            const double mass = remaining(static_cast<Station>(i)) * (fit.type->mass_kg + fit.type->fuel_kg) +
                                fit.rack_mass_kg;
            moment += mass * simulation::kStandardGravityM_s2 * carriage_->stations[i].left_m;
        }
    }
    return moment;
}

bool Loadout::category_three() const {
    // Air-to-ground stores and wing tanks. A centreline tank, pods and missiles stay in CAT I.
    for (std::size_t i = 0; i < station_count(); ++i) {
        const StoreFit& fit = carriage_->fits[fits_.at(i)];
        if ((carriage_->category_three >> i & 1U) != 0 && fit.type != nullptr &&
            fit.type->role != StoreRole::kAirToAir) {
            return true;
        }
    }
    return false;
}

std::string text_of(const Loadout& loadout) {
    std::string text;
    for (std::size_t i = 0; i < loadout.station_count(); ++i) {
        const auto station = static_cast<Station>(i);
        if (loadout.at(station).type != nullptr) {
            text += std::format("{}{}={}", text.empty() ? "" : ",", loadout.name_of(station),
                                loadout.at(station).code);
        }
    }
    return text.empty() ? "clean" : text;
}

core::Result<Loadout> loadout_from_text(std::string_view text, const Carriage& carriage) {
    const std::span<const LoadoutPreset> presets = carriage.presets();
    if (const auto preset = std::ranges::find(presets, text, &LoadoutPreset::id); preset != presets.end()) {
        return preset->loadout;
    }
    Loadout loadout(carriage);
    while (!text.empty()) {
        const std::string_view part = text.substr(0, text.find(','));
        text.remove_prefix(std::min(part.size() + 1, text.size()));
        const std::size_t equals = part.find('=');
        const auto station =
            std::ranges::find(carriage.stations, part.substr(0, equals), &StationPlace::name);
        const auto fit = std::ranges::find(
            carriage.fits, equals == std::string_view::npos ? "" : part.substr(equals + 1), &StoreFit::code);
        if (station == carriage.stations.end() || fit == carriage.fits.end()) {
            return core::Error{
                std::format("'{}' is neither a loadout such as {} nor a station with its store, such as {}",
                            part, presets.front().id, carriage.example)};
        }
        const auto place = static_cast<Station>(station - carriage.stations.begin());
        if ((fit->stations & on({place})) == 0) {
            return core::Error{std::format("Station {} cannot carry {}", station->name, fit->code)};
        }
        loadout.set(place, *fit);
    }
    return loadout;
}

simulation::AircraftConfiguration with_loadout(simulation::AircraftConfiguration aircraft,
                                               const Loadout& loadout) {
    // The approach speed is the one with a quarter of the fuel, and grows with the root of the weight.
    const auto landing_kg = [&] {
        return aircraft.empty_mass_kg + aircraft.payload_mass_kg + 0.25 * aircraft.fuel_capacity_kg;
    };
    const double clean_kg = landing_kg();
    aircraft.payload_mass_kg += loadout.mass_kg();
    aircraft.fuel_capacity_kg += loadout.fuel_kg();
    aircraft.response.approach_m_s *= std::sqrt(landing_kg() / clean_kg);
    aircraft.aero.cd_zero += loadout.drag_area_m2() / aircraft.aero.area_m2;
    if (loadout.category_three()) {
        // Pilots' forums give 16 to 18 degrees and 40% less roll; the flight manual was not at hand.
        aircraft.response.alpha_limit_rad = std::min(aircraft.response.alpha_limit_rad, glm::radians(17.0));
        aircraft.response.roll_rad_s *= 0.6;
    }
    return aircraft;
}

double takeoff_mass_kg(const simulation::AircraftConfiguration& clean, const Loadout& loadout) {
    return clean.empty_mass_kg + clean.payload_mass_kg + clean.fuel_capacity_kg + loadout.mass_kg() +
           loadout.fuel_kg();
}

std::vector<LoadoutRemark> remarks(const simulation::AircraftConfiguration& clean, const Loadout& loadout) {
    std::vector<LoadoutRemark> found;
    const double over_kg = takeoff_mass_kg(clean, loadout) - loadout.carriage().max_takeoff_mass_kg;
    if (over_kg > 0.0) {
        found.push_back(
            {std::format("OVER MAX TAKEOFF WEIGHT BY {:.0f} LB", std::ceil(over_kg / kKgPerLb)), true});
    }
    bool laser = false;
    std::string_view remark;
    for (std::size_t i = 0; i < loadout.station_count(); ++i) {
        const StoreFit& fit = loadout.at(static_cast<Station>(i));
        laser = laser ||
                (fit.type != nullptr && fit.type->role == StoreRole::kAirToGround &&
                 (fit.type->guidance == Guidance::kLaser || fit.type->guidance == Guidance::kLaserSatellite));
        remark = remark.empty() ? fit.remark : remark;
    }
    if (const auto pod = loadout.carriage().laser_pod; laser && pod && loadout.at(*pod).type == nullptr) {
        found.push_back(
            {std::format("LASER-GUIDED BOMBS WITHOUT A TARGETING POD ON {}", loadout.name_of(*pod)), false});
    }
    // Less than one Sidewinder on a wing tip is not worth a word: 186 lb at 16.6 ft.
    if (const double foot_pounds = loadout.left_heavy_n_m() / 1.3558179483; std::abs(foot_pounds) > 3'000.0) {
        found.push_back(
            {std::format("ASYMMETRIC: {} WING HEAVY, {:.0f} LB FT", foot_pounds > 0.0 ? "LEFT" : "RIGHT",
                         std::round(std::abs(foot_pounds) / 100.0) * 100.0),
             false});
    }
    if (!remark.empty()) {
        found.push_back({std::string(remark), false});
    }
    return found;
}

} // namespace circuit::aircraft
