# Bandwidth Saving Policy: Stage 6 live validation

Date: 2026-12-15. Status: partial runtime acceptance; expanded world budget and vanilla compatibility demonstrated at four active player records. High-load certification remains open.

## Test environment

User-provided live LAN session, original DFBHD executable 1.5.0.5, SHA-256 8BD3A5099BF3F9BACC2CFA956F07069BFCB1FC8E81B32D93E1AFA636BF10EF48. Host PID 16824 from E:/Novalogic/DFBHD_Reshade, UDP 17479; local original clients PID 9028 and 11480 from E:/Novalogic/DFBHD_Alt/BHD_VANILA_TEST_PUG. User also connected a notebook. Four active server player records (slots 0..3, state 8) observed. Slot 0 is the local record; three remote records send and receive traffic. No direct memory access to the notebook. The host DLL on disk matches the current Release build (SHA-256 2D01E83F6404B3D67D19D5F67166BA5D6D114808B52D014F8310A57B64691151).

Configured policy: distance 0, angle 0, occlusion 4 (1x), team 4 (1x), trajectory 0, player 50, world 32, trajectory budget 64, requested priority 0. All ten patch sites in the live host memory contain the expected detours. Both original clients retain native instructions at every site. No game settings, process memory, executable, or live session were changed for these measurements.

## Live measurements

Read-only sampling via process memory. 2080 samples over 19.995 seconds. Native server tick counter at 0x009ED5E8 advanced at 62.517 Hz. The three remote player records have native interval 3 ticks (nominal 48 ms); game-packet sequence advances were 417, 417 and 416, corresponding to 20.856, 20.856 and 20.806 Hz. Original clients' receive sequence advances were 417 and 416, matching the associated remote slots over this window. This is an end-to-end sequence comparison, not a packet-level loss or integrity audit. Both clients' highest and processed sequences agreed at the final sample.

| Remote slot | Server sequence advance | Peak observed queue nodes used / 1024 | Minimum observed free nodes |
| --- | ---: | ---: | ---: |
| 1 | 417 | 15 | 1009 |
| 2 | 417 | 13 | 1011 |
| 3 | 416 | 9 | 1015 |

Native transport pending counter sampled maximum: 0. These are sampled observations, not guaranteed absolute peaks. Host CPU time increased by approximately 0.19 CPU seconds over 20.28 elapsed seconds (0.94% of one logical core). No baseline comparison was performed, so incremental CPU cost is unknown. Client process CPU utilization was approximately one logical core each.

Native client per-63-tick statistics show median game payload received of 5386 and 5398 bytes per approximately 1.008-second interval, or about 5.34 and 5.36 kB/s. These exclude transport/network overhead and are not measured increases over vanilla. Server counters showed matching approximate outbound game-byte levels for remote slots. No packet capture was performed.

All four player entities were present in the host and both original local clients. At one cross-process snapshot, coordinate differences were small (under 0.2 world units per axis), including a moving player. This supports live entity replication, not measured latency or per-entity frequency. Ordinary priority values 1638401..1638415 represent equal base weight plus rotating tie keys; native forced sentinel 134217727 and zero recipient score were also observed. The requested-priority setting is zero, and rotating cursors changed among eligible records. Pending hint counts up to 3 were observed between selection cycles (native reception remains active).

## Expanded world budget evidence

Read the existing DLL diagnostic counters directly from the live host (addresses resolved from the actual compiled admission helper, counter order Player/Trajectory/World). First snapshot: admitted (0,0,46452), rejected (0,0,0). After 10.015 seconds: admitted (0,0,48194), rejected (0,0,0). Delta: 1742 extra world entity admissions, zero observed rejections. Thus the expanded world budget actually admits extra records beyond the original eight. Admission is not a delivery counter and does not certify the maximum of 32. Shared selection-list size was 23 in 490 of 491 samples, 4 in one sample; shared list is reused by several paths. Event ring record count remained 154 during this sample; historical ring occupancy does not mean 154 new eligible events per cycle. No extra trajectory or player admissions occurred.

## Remaining acceptance gates

- Original clients connected and actively exchanged state with the modified host: passed for this scenario. Direct notebook client inspection not performed.
- Host patch activation, default no-patch behavior (prior isolated launch), and nominal scheduler cadence: passed in the observed scenarios.
- Expanded world budget: exercised successfully, with limited load and no observed queue pressure.
- Player budget above 10: not exercised; four active records cannot trigger the original limit. Test with at least 12 eligible player records to exercise more than 10 remote candidates.
- Trajectory budget above 12: not exercised; need a burst with more than 12 newly eligible events for a recipient in one cycle.
- Each spatial setting individually, each requested-priority value, vanilla A/B bandwidth/CPU comparison, actual packet integrity/fragmentation/loss, maximum combined load, transitions, and prolonged stability remain unverified.
- All non-original ranges remain experimental. No claim of release-certified maxima.

Raw 20-second evidence saved in C:/Users/DUZ/AppData/Local/Temp/BHD_PolicyRuntimeAudit/live_sample.json. Earlier isolated launch verified original instructions at defaults and all ten detours with non-default settings; 39/39 automated tests passed in Stage 5. No functional source or build changes made in this live audit.

## Follow-up: 13 active players (2026-12-15, approximately 12:24 BRT)

Same live host PID 16824 and least-restrictive policy. 13 active state-8 records, including local host record and 12 remote recipients; all 13 had an eligible player entity. Eight locally accessible remote clients (PIDs 9028, 10648, 11480, 12464, 19904, 24992, 25320, 25832) retained all ten native instruction sites, while the host retained all ten detours. No process or settings were modified.

1853 samples over 19.997 seconds: host tick counter 62.459 Hz; remote game packet sequence rate 20.803–20.853 Hz with native interval 3 ticks; 4995 aggregate remote sequence increments. All 13 records remained state 8. Eight local original clients advanced 416–417 receive sequence numbers each, with processed/highest sequence difference zero at final sample. This is not a packet-level loss test.

Admission counters (Player/Trajectory/World) started at (31172,0,237815) accepted and (4,0,0) rejected; ended at (41172,0,256364) accepted and (4,0,0) rejected. Delta: 10000 additional player records, 18549 additional world records, zero additional trajectory records, zero new rejections. Approximately 2.002 extra player admissions per remote sequence increment, consistent with expansion from 10 to 12 eligible remote players per cycle. The four earlier player rejections occurred before the sample. Admission does not guarantee delivery of every individual update.

Peak sampled remote queue occupancy 26/1024 (2.54%), minimum free nodes 998; transport pending peak zero. Host CPU approximately 0.703% of one logical core over the sample, not a vanilla A/B comparison. Local client median received game bytes 10289–10304 per approximately 1.008-second native statistics interval (~10.2 kB/s per client), excluding transport overhead. Median aggregate remote outbound game bytes 121797 per interval (~120.8 kB/s). Event ring occupancy 236–239 historical records; no burst above native trajectory limit was demonstrated.

Player update budget expansion now demonstrated in a live session with 13 active players and unmodified local clients. World budget expansion reconfirmed. Remaining gates: high-load trajectory events, individual intermediate settings, vanilla A/B comparison, packet-level integrity/loss/fragmentation, prolonged and higher-population load. The configured caps 50/32/64 are not release-certified. Raw evidence: C:/Users/DUZ/AppData/Local/Temp/BHD_PolicyRuntimeAudit/live_13players.json.

## Five-minute active gameplay and original-client delivery test (2026-12-15)

Completed 300.01 seconds of randomized movement, jumping, firing and reloading inputs targeting nine local game windows (including the host's playable record). The other four player records were not controlled remotely. All 13 player entities were observed moving by the original client; the automation stopped issuing inputs when the controlled record was not playable and released its keys/buttons at the end. Actual jump counts were not independently verified. Local projectile sequence advanced 300 steps before plateauing; ammunition depletion is a possible explanation, not independently established. No executable or live game configuration was changed.

All measurement data in this follow-up came from original remote client PID 9028 (entity ID 3), not the host. Read-only memory sampling of the client over 299.985 seconds yielded 12,220 samples. All samples contained 13 active entity records. Receive sequence advanced from 24199 to 30449 (6250 increments, 20.834 Hz). Sampled sequence transitions were exclusively 0 or 1, and the highest received sequence equaled the processed sequence in every sample. Client tick counter advanced at 62.503 Hz. Native median received game-byte snapshot was 10531 bytes per approximately 63 ticks (~10.45 kB/s). No claim of a wire-level retransmission or fragmentation audit.

A separate 90.003-second window within the exercise captured the native client's receive buffer and the most recently consumed receive-ring node's retained packet length. The sampler required stable ring metadata, matching processed sequence, and valid complete native submessage framing. It captured 1875 consecutive distinct packets (sequence 28041..29915 inclusive), with zero failed parse attempts. This was a read-only inspection of already received game packets; Windows PktMon was unavailable due to access denial. Exact message inspection was not performed for the full five-minute duration.

| Metric | Observed result |
| --- | ---: |
| Packets containing all 12 remote player IDs | 1875/1875 |
| Player update messages (0x12, IDs 0..12 excluding own ID 3) | 22500 |
| World update messages (0x12, IDs 256 and above) | 9375 (5 per packet) |
| Trajectory event messages (0x03) | 174 |
| Maximum trajectory events in a packet | 2 |
| Game packet size min / median / max | 485 / 485 / 667 bytes |
| Mean game packet size | 494.245 bytes |
| Total captured game bytes | 926709 |

Each of the 12 remote player IDs appeared exactly 1875 times, equivalent to approximately 20.83 updates per second per remote player. Each appeared first in the player-message order 156 or 157 times, consistent with equal ordinary priority plus a rotating opportunity. Thus delivery above the native player cap is directly demonstrated on an unmodified client, not only inferred from server admission counters. The five world messages per packet confirm world-state delivery but do not independently establish which candidate entries exceeded the native world cap; prior host-side admission evidence still applies. Trajectory event reception was confirmed, but no packet exceeded 12 trajectory events, so expansion above the native cap remains untested. These data do not individually certify each spatial setting or the highest configurable budgets. No vanilla A/B baseline or prolonged high-population soak was performed in this follow-up.

Raw evidence: C:/Users/DUZ/AppData/Local/Temp/BHD_PolicyRuntimeAudit/client_motion_5min.jsonl and client_motion_packets.jsonl. All input automation completed and all held inputs were released. No games were closed.

## A/B comparison: correct original executable without the BHD Player Config DLL

2026-12-15. The previous attempt with csgo.exe was excluded because its on-disk executable differed by 278 .text bytes from dfbhd.exe. The replacement host PID 21340 used E:/Novalogic/DFBHD_Reshade/dfbhd.exe with identical SHA-256 to the modified-session executable (8bd3a5099bf3f9bacc2cfa956f07069bfcb1fc8e81b32d93e1afa636bf10ef48). All ten policy sites contained original instructions. Module enumeration confirmed only the system WINMM.dll (C:/WINDOWS/SysWOW64/WINMM.dll). Thirteen active state-8 player records were verified, including twelve remote recipients. Eight local remote client processes and the playable host window received the same type of randomized input automation as in the modified run. The observer was the same original client process PID 9028 (entity ID changed from 3 to 2 after reconnection). Four external players were not directly controlled. Random inputs, ammunition, deaths, player positions and the exact 90-second packet sampling windows were not identical; this is a practical gameplay comparison, not a deterministic replay.

| Client measurement | Original | Modified policy | Difference |
| --- | ---: | ---: | ---: |
| Motion observation duration (s) | 299.990 | 299.985 | Comparable |
| Read-only motion samples | 12233 | 12220 | Comparable |
| Receive sequence increments | 6250 | 6250 | 0 |
| Receive sequence rate (Hz) | 20.8340 | 20.8344 | Essentially unchanged |
| Client tick counter rate (Hz) | 62.4987 | 62.5031 | Essentially unchanged |
| Packets parsed in 90 s | 1876 | 1875 | Both consecutive, zero parse failures |
| Distinct remote players updated per packet | 10 | 12 | +20% |
| Packets containing all 12 remote IDs | 0% | 100% | +100 percentage points |
| Mean update rate per remote player (Hz) | 17.362 | 20.834 | +20.0% |
| Lowest observed individual update rate (Hz) | 3.532 | 20.834 | 5.90x |
| Highest observed individual update rate (Hz) | 20.834 | 20.834 | Unchanged |
| Mean world update messages per packet | 1.333 | 5.000 | +275.05% |
| Mean world update messages per second | 27.775 | 104.172 | +275.05% |
| Trajectory messages total | 188 | 174 | Different event workload |
| Trajectory messages maximum per packet | 3 | 2 | Native cap 12 not exercised |
| Game packet min/median/max (bytes) | 298/325/527 | 485/485/667 | Larger packets |
| Mean game packet bytes | 344.418 | 494.245 | +43.50% |
| Mean game bytes/s from parsed packets (decimal kB/s) | 7.176 | 10.297 | +43.50% |
| Median native received-byte statistics converted to decimal kB/s (5 min) | 7.154 | 10.448 | +46.05% |

Both five-minute receive sequence traces contained only 0 or 1 increments between samples, and all samples retained 13 active player entities. Highest vs processed sequence differed by one in one original sample and by zero in every modified sample. These observations do not measure wire-level packet loss, retransmission or IP fragmentation. All 90-second game-packet framing was parsed successfully. Original individual remote rates (ascending, rounded Hz): 3.53, 6.54, 17.26, 17.28, 19.45, 19.57, 20.70, 20.75, 20.77, 20.83, 20.83, 20.83. Modified rates: all twelve 20.83 Hz. Entity IDs cannot be treated as identical player identities across sessions. Original first-in-packet player ordering was uneven (most frequent ID 737 of 1876); modified first-in-packet appearances were 156 or 157 each. The client confirms actual delivery of 12 player updates per game packet rather than just server-side admission. World messages are counted by native entity IDs >=256; this result does not independently establish that the candidate cap of 8 was exceeded, although earlier server admissions did establish expansion.

Separate 20-second host snapshots: original tick rate 62.520 Hz, modified 62.459 Hz; highest sampled remote queue occupancy 19/1024 (1.86%) vs 26/1024 (2.54%); transport pending peak zero in both. Original median aggregate outbound game payload 89932 bytes per 63 ticks (~89.246 kB/s), modified 121797 (~120.750 kB/s, +35.30%). Host CPU 1.172% vs 0.703% of one logical core, respectively; the earlier modified sample had a different activity profile and other DLL settings may affect CPU. No causal CPU improvement or regression can be inferred. Native receive rate stats and parsed game byte counts exclude transport overhead. No disconnects observed during the measurement windows; all local processes remained responsive. No executable, config, or game memory was modified by the measurement, and automation released held inputs at completion.

Raw evidence: C:/Users/DUZ/AppData/Local/Temp/BHD_PolicyRuntimeAudit/correct_motion_5min.jsonl, correct_motion_packets.jsonl, correct_host_20s.json, correct_comparison.json; modified evidence in client_motion_5min.jsonl, client_motion_packets.jsonl and live_13players.json. The previous csgo.exe run is excluded from the reported baseline. A/B player delivery and bandwidth comparison now completed for 13 players. High-load trajectory limits, intermediate configurations, maximum-population stress, matched CPU baseline, wire-level integrity and prolonged soak remain pending; caps remain experimental.
