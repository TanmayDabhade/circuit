#pragma once

namespace circuit::simulation {

/// Version of the public simulation contract: every type and function documented in
/// docs/specifications/SIMULATION_CONTRACTS.md. Increment it whenever a field, unit, sign, frame or ordering
/// rule changes. Recorded flights and network messages will carry it.
inline constexpr int kContractVersion = 8;

} // namespace circuit::simulation
