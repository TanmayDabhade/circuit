#pragma once

#include "engine/rendering/clouds.h"

namespace circuit::game {

/// The air outside, with the water in it.
struct MoistAir {
    double temperature_k = 288.15;
    double pressure_pa = 101'325.0;
    double vapour_pa = 0.0; ///< Partial pressure of the water vapour.
};

/// Of water vapour over liquid water. Magnus formula as in the WMO's Guide to Instruments (No. 8), annex 4.B.
double saturation_pressure_pa(double temperature_k);

/// Share of saturation at a height above sea level. Estimated: moister the more clouds there are, damp at
/// their base, dry above them.
double relative_humidity(double height_m, const rendering::CloudLayer& clouds);

/// The standard atmosphere with that humidity.
MoistAir moist_air(double height_m, const rendering::CloudLayer& clouds);

/// Water that turns to mist, in kg/m3, where the pressure falls by this share, 0 to 1, too quickly for heat
/// to get in. The heat that condensing sets free is left out, so this is an upper limit.
double condensed_kg_m3(const MoistAir& air, double pressure_drop);

/// Whether the exhaust of a jet engine leaves a trail: the criterion of Schmidt and Appleman. While exhaust
/// and air mix, temperature and vapour change along a straight line; a trail forms if that line reaches
/// saturation over water.
bool leaves_contrail(const MoistAir& air);

} // namespace circuit::game
