# Bandwidth Saving Policy: Stage 2 Spatial & Contextual Prioritization

Status: DLL implementation built; automated score/configuration tests passed. Live dedicated/listen-server validation with vanilla clients is still pending.

## Configuration

The five controls are read from the [BandwidthSavingPolicy] INI section at startup. Restart the game after changing values. Missing or unsupported values resolve to the native defaults. The GUI and remaining four options are deliberately deferred to their agreed stages.

| Key | Original | Accepted alternatives |
| --- | --- | --- |
| DistancePriorityStrength | 100 (factor 100 to 0, 1000 world units) | 75, 50, 25, 0 |
| AnglePriorityStrength | 100 (native weights 2x, 3x, 4x, 5x, 8x) | 75, 50, 25, 0 |
| OcclusionPriorityMultiplierX4 | 12 (3x) | 10 (2.5x), 8 (2x), 6 (1.5x), 4 (1x) |
| TeamPriorityMultiplierX4 | 6 (1.5x) | 5 (1.25x), 4 (1x) |
| TrajectoryPriorityStrength | 100 (factor 1024 to 0) | 75, 50, 25, 0 |

All controls default to original behavior. The multiplier values are stored in quarter units to avoid floating-point INI conversions.

## Implementation

- The native player distance, angular bucket and LOS calculations are retained. A conditional trampoline at 0x004AEABE permits ordinary scoring beyond the original 1000-unit branch only when the distance strength is non-original and the current instance is a multiplayer server.
- The arithmetic block at 0x004AEB8C is replaced only for non-original player priority settings. The native arithmetic is copied into a fallback trampoline for non-server and non-multiplayer invocations. Native eligibility checks and forced priority sentinel 0x07FFFFFF are not changed.
- Player weights use exact quarter-unit factors: D4 = 400 - (strength/25)*(100-D); A4 = 4 + (strength/25)*(A-1); visibility and team factors use the configured multiplier or 4. The product is multiplied by 64, with a bounded recipient-specific rotating tie key (1..51) added for positive ordinary scores. Its maximum remains below the forced priority sentinel. Zero-weight entries keep their native zero score and native rotating selection opportunity.
- For non-original trajectory strength, the native call at 0x004AF635 is redirected to a wrapper that invokes 0x004A33D0 and scales nonnegative scores toward a constant 1024. Negative exclusion scores, the event watermark, native eligibility and event count remain unchanged.
- Server role and multiplayer flags are evaluated at runtime, not only at DLL startup. The settings do not change remote client behavior. Original player controls leave their two sites untouched even when trajectory priority is changed independently.
- Installation verifies the x86 PE image size, hashes of the inspected native routines, and the exact bytes of each selected patch site. The executable identity checks are intentionally conservative. All selected sites must be validated and made writable before any patch bytes are written.
- Neither the selection budgets nor the client-requested priority budget have been changed. No additional packets, protocol changes, serializer changes, client changes, or tick-rate changes are introduced.

## Validation and limits

The automated bandwidth_saving_policy test covers native score equivalence, distance boundaries, independent neutralization, partial strengths, rotating tie order, forced-priority bounds, trajectory exclusion, INI parsing, defaults and unsupported executable rejection. It does not exercise the injected stubs inside the actual game or verify network delivery.

Full multiplayer validation belongs to Stage 6. In particular, expanding ordinary scoring beyond 1000 units may increase native LOS calculation work; measure server CPU time under realistic loads. Flattening priorities does not increase the original 10-player selection budget. The separate world-entity distance sort is unchanged.
