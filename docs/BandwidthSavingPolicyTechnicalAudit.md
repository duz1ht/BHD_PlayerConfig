# Bandwidth Saving Policy: Stage 1 Technical Audit

Date: 2026-12-15
Status: Static audit completed. Runtime safety and expanded-budget compatibility remain unverified.
Scope: Nine existing recipient-relative server mechanisms only. No tick-rate, wire-format, interpolation, rendering, or client changes.

## Evidence and target
- Decompiled source: C:/Users/DUZ/Desktop/CodeProjects/DFClones/re_bhd/bhdgame_rea/dfbhd-pseudocode.c.
- Binary inspected with dumpbin: E:/Novalogic/DFBHD_Alt/BHD_VANILA_TEST_PUG/dfbhd.exe.
- SHA-256: 8BD3A5099BF3F9BACC2CFA956F07069BFCB1FC8E81B32D93E1AFA636BF10EF48.
- PE version-resource fields were empty; use the hash and expected instruction bytes, not a version label alone.
- Repository: BHD_PlayerConfig. Reviewed AGENTS.md, patch_settings.h, bhd_patches.cpp, code_patch.h and existing source layout. Knowledge_Base remains untouched.
- Addresses below are virtual addresses in the inspected executable, not approved patch offsets.

## 1. Verified native mechanisms

| UI option | Native behavior | Evidence |
| --- | --- | --- |
| Distance-Based Priority | D = max(0, 100 - floor(d/10)); ordinary spatial scoring skipped beyond 1000 world units | 0x4AE850; comparison at 0x4AEABE |
| Angle-Based Priority | Weights 8, 5, 4, 3, 2; internal angular thresholds 8, 16, 32, 64, not degrees | 0x4AE850; 0x4AEB5C..0x4AEB82 |
| Occlusion-Based Priority | Unobstructed LOS receives 3x; obstructed receives 1x | 0x4AE850; LOS 0x4C3FA0; multiply 0x4AEBB5 |
| Team-Based Priority | Different team byte receives 1.5x, integer truncation | 0x4AE850; 0x4AEBBF..0x4AEBC4 |
| Trajectory Distance-Based Priority | Nonnegative priority max(0, 1024 - d), using approximate distance to projected trajectory; own-source exclusion -1 | 0x4A33D0; used in 0x4AF590 |
| Player Update Budget | At most 10 eligible sorted player entries examined per selection | 0x4AEC00; cmp edi,10 at 0x4AED79 |
| World Entity Update Budget | At most 8 sorted candidate entries examined; entries without serializers can consume slots | 0x4AF220; cmp eax,8 at 0x4AF562 |
| Trajectory Event Update Budget | At most 12 eligible nonnegative-score events selected | 0x4AF590; cmp esi,12 at 0x4AF673 |
| Client-Requested Priority Budget | At most 2 accepted eligible distinct hints; stored list cap 51 IDs | 0x49C5F0; 0x4AE850; cmp ebx,2 at 0x4AE86A |

Distance uses the native approximate norm and fixed-point conversion. No meter conversion is established. A zero priority is not an exclusion: a zero-score entry can still be selected. The trajectory distance is to the projected line, not a verified finite segment. Events beyond 1024 units remain eligible with zero priority. The player distance control must explicitly address the outer 1000-unit branch; changing only the inner weight does not neutralize it.

## 2. Candidate controls and dropdown ranges

All defaults must use exact native behavior. Non-default strengths are proposed design choices, not original game settings.

| Group | Option | Candidate values (Original first where applicable) |
| --- | --- | --- |
| Spatial & Contextual Prioritization | Distance-Based Priority | Original (100 to 0; 1000 units), 75% strength, 50%, 25%, Disabled (constant 100) |
| Spatial & Contextual Prioritization | Angle-Based Priority | Original (2x to 8x), 75% strength, 50%, 25%, Disabled (1x) |
| Spatial & Contextual Prioritization | Occlusion-Based Priority | Original (3x), 2.5x, 2x, 1.5x, Disabled (1x) |
| Spatial & Contextual Prioritization | Team-Based Priority | Original (1.5x), 1.25x, Disabled (1x) |
| Spatial & Contextual Prioritization | Trajectory Distance-Based Priority | Original (1024 to 0; 1024 units), 75% strength, 50%, 25%, Disabled (constant 1024 for eligible events) |
| Update Budgets | Player Update Budget | Original (10), 15, 20, 30, 40, 50 |
| Update Budgets | World Entity Update Budget | Original (8), 12, 16, 24, 32 |
| Update Budgets | Trajectory Event Update Budget | Original (12), 18, 24, 36, 48, 64 |
| Client-Requested Prioritization | Client-Requested Priority Budget | Disabled (0), 1, Original (2), 3, 4 |

Budget values above native are LAB TEST candidates, not certified production limits. The player candidate ceiling of 50 follows the maximum allocation of 51 player records (0x4B13D0), minus the recipient; actual eligible count can be lower because of the server record and other filters. The event ring holds 256 records (0x4AA570); 64 is a proposed test cap, not a proven safe or native limit. World entity list capacity is dynamically based on the sum of two entity counts; 32 is a deliberately conservative test cap, not a proven safe maximum.

For partial strengths use D_s = 100 - s*(100-D), A_s = 1+s*(A-1), T_s = 1024-s*(1024-T) with s in [0,1]. Use suitable integer/fixed-point arithmetic with a shared scale, preserve the native integer truncation and original early branch when all relevant settings are Original, and keep ordinary scores below native forced-priority sentinel 0x07FFFFFF. For disabled trajectory priority preserve -1 exclusion and all event eligibility checks. Do not change event age/cursor, local-entity ownership, serialization, or reliable/unreliable message type.

## 3. Coupling and fairness

- The native hint cap is shared with the rotating priority calculation: the rotating loop compares its count against 4 - min(hint count, 2). It can repeatedly mark the same eligible player during one invocation because the cursor advances only on an invalid entry inside that loop. Do not interpret this as four distinct guaranteed rotating slots.
- Do not merely patch the hint cap immediate to a large value. For non-original values, bound the rotating allowance, preserve at least one rotating opportunity, deduplicate hints, consume/reset the pending list even when disabled, retain the 51-ID storage cap, and ensure that requested priority cannot monopolize the effective player budget. Preserve the exact original branch at value 2.
- Flattening spatial priorities can create persistent ties. With non-original settings, use recipient-specific rotating tie order (or native rotation where adequate) to avoid starvation; no separate user-facing option is needed. Verify that default selection and order are unchanged.
- World entities already have a separate ascending distance sort and up to five entries per invocation whose keys are set to zero using a rolling cursor. This is distinct from player distance scoring. The agreed nine-option scope does not include a separate control for world-entity distance ranking. Preserve that behavior; disclose that the world budget alone does not disable world distance ranking.
- The event loop advances its recipient watermark to the current server sequence even when the event budget is exhausted. Unselected events are not automatically deferred to the next cycle by this path. Preserve the watermark; increasing the budget can reduce event omission, not just waiting time.

## 4. Packet and queue audit

| Layer | Verified native constraint |
| --- | --- |
| Selection list | 0x4BD200 allocates 12 + 16*N bytes; 0x4BD280 rejects insertions beyond capacity. |
| Player records | 0x4B13D0 accepts 1..51 records; native server count is clamped at 51. |
| Event records | 0x4AA570 maintains 256 records in a ring. |
| Serialization scratch | 0x4AEC00 and 0x4AF220 use 1024-byte temporary buffers, then call 0x49FCD0. |
| Per-message enqueue | 0x432640 accepts payloads up to 640 bytes; queue replacement/failure can occur if no free node exists. |
| Per-recipient queue | 0x432510 initializes 1024 nodes, each 668 bytes including metadata. |
| Wire message | 0x431CB0 adds 2, 3, or 4 bytes depending on payload length. |
| Game packet aggregation | 0x4A4030 uses an 8184-byte message area plus an 8-byte sequence header; checks remaining space against payload + 10 before packing. |
| Game receive | 0x423F90 passes 8192 to 0x432070, which rejects a reported message length above the caller's capacity. |
| UDP layer | 0x5BD870 allocates 65536-byte transport buffers; 0x5BE580 adds native framing and 0x5BFF30 sends a UDP datagram with checksum framing. Large transport buffers do not relax the game packet limit or prevent IP fragmentation. |
| Transport queue | 0x5C19E0 drops when occupancy exceeds 4085; optional path has a lower 2047 threshold. |
| Trajectory event | 0x49E1A0 serializes 28 payload bytes; 31 bytes including normal submessage framing. |

Do not increase existing packet or receive buffer limits, modify wire format, or send extra game packets per update cycle. Combined expanded budgets must be governed by actual serialized sizes, queue occupancy, native packing headroom, and normal traffic reservations. Example: 50 player + 32 world records at the 640-byte queue payload ceiling cannot possibly fit in one 8192-byte game packet; the actual typical payload must be measured. The packer's own bounded path prevents an immediate linear stack overflow but can defer traffic or allow queue replacement; it is not proof of reliable delivery. Protect critical native traffic and do not change reliability flags. Use conservative runtime admission of extra records, count rejected/deferred additions, and retain original behavior at defaults. Larger UDP datagrams may fragment across typical internet MTUs, so test loss and datagram size rather than treating 8192 bytes as a recommended payload.

## 5. Server-only integration design

Native server role is DAT_009f2190, checked in the main update callback 0x4B4970 and serializer 0x485A40. Multiplayer flag is DAT_009f2188; DAT_009f2194 represents local client participation and must not be used alone to decide host authority. The regular scheduler 0x4AABD0 calls 0x4AE070 then 0x4A4030 per recipient; preserve its countdown and reload at recipient offsets 0xAEE30 and 0xAEE2C. Also account for other native callers of 0x4AEC00. Require server role and multiplayer state at invocation, not only DLL startup (role can change). Dedicated and listen-server hosts must use the same policy; a remote-only client must never execute modified behavior. Keep original eligibility and filters.

Follow existing patch validation practices in code_patch.h and bhd_patches.cpp; validate executable identity and expected bytes before installation, fail closed to native behavior if unsupported, use a transactional patch group, and avoid editing unrelated features. Keep settings original by default and preserve original branches for default behavior. No patch or executable was changed in Stage 1.

## 6. Runtime acceptance gates

1. Establish vanilla baseline on a controlled LAN and capture per-recipient selected/serialized/queued/packed/received counts, actual bytes and inter-send intervals.
2. Compare Original configuration against unmodified host, including selected identities, message types and sizes, queue behavior, and update cadence. Exercise both dedicated and listen-server modes.
3. Test each spatial control across near/far, visible/occluded, different angular buckets, same/different teams and trajectory distances, including boundaries at 1000 and 1024 units.
4. Increase one budget at a time using original clients; verify no dropped critical messages, persistent queue growth, serialization failures, receiver rejection, starvation or excessive CPU cost.
5. Test combined maximum candidates under representative and worst-case entity/event loads, high player counts, join/leave and map transitions, latency/loss, and prolonged operation. Record packet fragmentation and actual receive rates.
6. Release only ranges passing these gates; reduce candidate caps if necessary. No runtime-certified expanded maximum exists yet. Instrumentation should remain private to test builds or server logs; no remote-client DLL required.

## Stage 1 disposition

All nine native mechanisms are confirmed by static analysis; several limits were independently confirmed in x86 disassembly. Original values, candidate controls, dependencies and structural ceilings are documented. Runtime-certified expanded maxima, actual payload distributions and vanilla compatibility remain open and require a test implementation. This audit is the sole repository change.
