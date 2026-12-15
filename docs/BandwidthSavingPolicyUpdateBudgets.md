# Bandwidth Saving Policy: Stage 3 Update Budgets

Status: implemented in the DLL; x86 Release build and automated tests passed. Expanded settings are experimental pending vanilla multiplayer validation.

## Configuration

All three controls belong to the existing [BandwidthSavingPolicy] section. The game reads them at startup; restart after editing the INI. The graphical controls are deferred to Stage 5.

| Key | Original | Accepted candidate values |
| --- | --- | --- |
| PlayerUpdateBudget | 10 | 10, 15, 20, 30, 40, 50 |
| WorldEntityUpdateBudget | 8 | 8, 12, 16, 24, 32 |
| TrajectoryEventUpdateBudget | 12 | 12, 18, 24, 36, 48, 64 |

Invalid or absent values resolve independently to the original setting. Values are upper bounds on native candidate selection, not guaranteed message counts. No unlimited option is exposed. The default path does not install any budget hook.

## Native implementation

| Path | Selection limit site | Native enqueue call | Periodic caller return |
| --- | --- | --- | --- |
| Player | 0x004AED79 | 0x004AEE06 | 0x004AE0C5 |
| Trajectory | 0x004AF673 | 0x004AF6B1 | 0x004AE0CB |
| World entity | 0x004AF562 | 0x004AF556 | 0x004AE0DD |

The inspected executable confirms the original loop comparisons (10, 12, 8) and their branch destinations. The x86 stubs extend them only in the normal 0x004AE070 server update dispatcher, with both native server and multiplayer flags set. Other calls to the player update path (for example, spawn and attachment-related state updates) retain the native limit. The world loop's counter store and the trajectory event watermark are preserved.

Each expanded path also intercepts its native call to 0x0049FCD0. The original candidate indices are passed through unconditionally. Additional candidates are admitted using the actual serialized size and recipient queue state. Accepted messages tail-call the same native enqueue function with the original five arguments and unchanged message ID, reliability and payload; denied extra messages skip that enqueue call. Selection order, eligibility, native rotation, codecs, scheduler and original packet assembly remain unchanged.

## Conservative admission

- Native queue layout: recipient + 0x6964; 1024 nodes of 0x29C bytes, first node at queue + 0x2C. Validate free/used counts, the free-list head, pending node addresses, owner, links, flags and payload sizes. Invalid or inconsistent state rejects extra records only.
- Sum the serialized payload plus 10 bytes per pending, unassigned message, matching the original packet packer's conservative space check. Already assigned messages still consume nodes but are not included in the current packet packing charge.
- Require the extra payload to be between 1 and 640 bytes, the native enqueue ceiling. Keep the original 8184-byte message area (8192 bytes including its 8-byte game packet header).
- Reserve 1024 bytes and 64 free nodes for other ordinary traffic. In the native player -> trajectory -> world order, additionally reserve 8 * 650 bytes / 8 nodes for later original world messages, and 12 * 38 bytes / 12 nodes for later original trajectory messages, as applicable. This deliberately pessimistic reserve can limit achievable expansion.
- Do not admit extra messages to the in-process local connection, whose aggregate buffer has a separate native limit. Reject extras when the native UDP transport pending count exceeds 2047 (conservative headroom), or the count is invalid.
- Record aggregate admitted/rejected extra candidate counts separately for the three paths. These are admission decisions, not delivery statistics. No public telemetry/UI is added in this stage.

These protections avoid intentionally expanding native buffers, forcing queue replacement for additional entries, or adding send calls to the scheduler. They do not establish that all traffic will fit on every network path. The generic 1024-byte reserve, 64-node reserve, and transport pressure threshold are conservative engineering choices, not native defaults or measured production limits. IP fragmentation, actual delivery, and queue stability must still be measured.

## Compatibility and validation

The budget hooks share the existing transactional installation group with the Stage 2 spatial hooks. Verify the original image identity, native routine fingerprints and exact selected instruction bytes before applying any modifications. Unsupported executables fail closed. Only the host DLL is needed by design; no protocol or client changes have been introduced.

Tests cover accepted/invalid INI settings, default preservation, native budget values, boundary checks for packet/queue headroom, and synthetic native queue traversal including assigned messages and malformed queue state. They do not prove that the injected machine code or expanded network traffic works in a live game.

The original 10/8/12 entries remain unfiltered by the new admission checks. The original world entity distance ordering remains intact. Events denied by admission or beyond the selected count are not guaranteed a retry by the native event watermark path. Actual maxima may be reduced after Stage 6 testing.
