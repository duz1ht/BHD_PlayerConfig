# Bandwidth Saving Policy: Stage 4 Client-Requested Prioritization

Status: implemented in the DLL and built for x86 Release. Automated tests validate the policy and configuration. Live multiplayer validation remains pending.

## Configuration

[BandwidthSavingPolicy]
ClientRequestedPriorityBudget=2

| Value | Meaning |
| --- | --- |
| 0 | Disabled: no requested special priority; rotating priority remains active |
| 1 | Up to one distinct eligible requested player |
| 2 | Original: execute the unmodified native mechanism |
| 3 | Up to three distinct eligible requested players |
| 4 | Up to four distinct eligible requested players |

Absent or invalid values fall back to 2. Settings are read at startup; restart the game to change them. Stage 5 will expose the graphical control.

## Native behavior and evidence

The native message 0x35 handler at 0x0049C5F0 stores up to 51 byte entity IDs per recipient (count at +0x692F, IDs at +0x6930). The priority calculator at 0x004AE850 clamps its requested count to 2 and couples that count to the rotating allowance. Disassembly confirms that the cursor is advanced before the rotating search and after an ineligible record, but is not advanced when a valid rotating record is marked. Thus, although the native loop counts multiple successful iterations, it can repeatedly mark the same record. Requested hints are awarded the same forced-priority sentinel, 0x07FFFFFF, as the rotating record. The original ordinary scoring block begins at 0x004AEA1D.

## Implementation

- The new hook is installed at 0x004AE86A only when ClientRequestedPriorityBudget differs from 2. It shares the existing validated transactional patch group.
- The trampoline invokes the replacement forced-priority prefix only on a multiplayer server. It restores general-purpose registers, falls back to the complete original prefix if the role or required record state is invalid, and otherwise resumes the native ordinary scoring block.
- The replacement uses the existing recipient cursor and player records. It clears the original priority fields, finds one distinct eligible rotating candidate, then applies the requested cap to eligible distinct IDs from the original pending list. It excludes the recipient, its own entity, inactive/non-playing records, missing entities, and records excluded by the native entity flag.
- Duplicate, invalid and already-rotating IDs do not consume the requested budget. The 51-ID input limit remains unchanged. The list is consumed even when the option is disabled.
- At least one ordinary selection slot is reserved in addition to the rotating opportunity whenever the configured player budget allows it. The forced set cannot monopolize the original 10-entry selection limit; the configured requested cap is at most four.
- All forced scores retain the original sentinel; the Stage 2 ordinary scoring formula and Stage 3 admission rules remain separate.
- A review of the original ordinary-scoring loop confirmed that its local candidate index starts at zero. The Stage 2 rotating tie-break now uses that zero-based index directly, rather than subtracting one.

## Compatibility and limitations

The setting applies a uniform server-side rule to every recipient using the native hint protocol. It does not add messages, change their format, alter client hint generation, increase tick rate, or require a client DLL. A requested priority is not a guarantee that the native serializer, queue or network will deliver an update.

For non-original settings, the explicit single distinct rotating opportunity and the ordinary-slot reserve are conservative implementation decisions. Setting 2 preserves the original native behavior, including its original rotating loop. The GUI is intentionally unchanged in this stage.

Tests cover all values, invalid/default configuration, duplicate and invalid hints, recipient exclusion, rotation and wraparound, repeated requests, ordinary-slot reservation, the 51-ID cap and empty candidate sets. The injected trampoline and delivery to original clients still require runtime validation in Stage 6.
