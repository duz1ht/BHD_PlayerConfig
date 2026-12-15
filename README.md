# BHD Player Config

A `winmm.dll` proxy with quality-of-life improvements for **Delta Force: Black Hawk Down** (`dfbhd.exe`). The DLL forwards Windows multimedia calls to the original 32-bit system WinMM library and applies the patches selected in `bhd_player_config.ini`, with built-in defaults when keys are absent. The project also includes a standalone configurator for settings, crosshairs, Aimpoints, HUD layout, player names and server-side bandwidth policy.

## Installation

1. Copy the **32-bit** `winmm.dll` to the same directory as `dfbhd.exe`.
2. Copy `BHD Player Config.exe` and `bhd_player_config.ini` to the same directory. Keep the game's existing `localres.pff` and `dfvplr.sav` there for the crosshair and name editors.
3. Open `BHD Player Config.exe`, adjust the options and click **Apply**.
4. Launch the game normally. Restart it after changing settings.

Example:

```text
Game directory/
├── dfbhd.exe
├── winmm.dll
├── BHD Player Config.exe
├── bhd_player_config.ini
├── localres.pff
└── dfvplr.sav
```

The configurator always reads and writes `bhd_player_config.ini` beside its own executable. The DLL reads that same filename from the game directory. Keep the DLL, configurator and INI together. The INI file is optional; if it is missing, the DLL uses the default values shown below. The configurator can create it by clicking **Apply**. You can also edit it manually, using `1` to enable a boolean option and `0` to disable it. HUD aspect mode, model detail and Aimpoint fields use the numeric values documented below. Close the game before changing archive or save-file contents.

### Configurator

| Tab | Function |
| --- | --- |
| **Settings** | Display, Mouse & Cursor, Camera & Viewmodel, Multiplayer, Audio, Movement, HUD, Fonts, Graphics & Performance and Menus options, including camera rotation and 3DI model detail selectors. Diagnostic telemetry controls are highlighted separately. |
| **Crosshair** | Style and color selectors for generated crosshairs, a 16:9 preview and editing of the current PFF crosshair. |
| **Aimpoint** | Independent customization of the three native CAR15 and CAR15/M203 reticle slots, with a preview. |
| **HUD** | Adaptive Aspect Ratio (default), Original Game (4:3 Stretched), 4:3 Non-Stretched, 16:9, 21:9 or 32:9. |
| **Name Editor** | Edits existing player names in `dfvplr.sav` using the Character Map. |
| **Server Side** | [Bandwidth Saving Policy](#server-side): independent host-only network settings. |

**Apply** saves the active page's pending changes (called **Apply Crosshair** on the Crosshair page). **Defaults** on Settings loads the project defaults into the controls without saving. Restart the game after applying DLL settings. See [Server Side](#server-side) for the independent server configuration workflow.

The Name Editor requires the game's existing `dfvplr.sav` beside the application. Names must contain 1-15 supported characters. The editor checks whether the save has changed on disk before applying, writes through a temporary file and creates `dfvplr.sav.bak`. Close the game before editing names.

The Crosshair tab works directly with `coma20mm.tga` inside `localres.pff`, which must be beside `BHD Player Config.exe`. **Load Current Crosshair** reads the current image from the archive and recognizes matching generated choices; other images appear as a custom/current crosshair. Applying a choice rebuilds a temporary PFF beside the original, verifies the replacement and then replaces `localres.pff`; it does not create a separate TGA or installer. Close the game before applying so it is not holding the archive open. The configurator supports the BHD PFF3 layout with 36-byte entry records and preserves the other archive entries and trailing data.

When upgrading from this project's earlier `dinput8.dll` proxy, remove that DLL
before installing `winmm.dll`, so the patches are not applied twice.
Copy your previous settings from `dinput8.ini` to `bhd_player_config.ini`. The new proxy does
not read `dinput8.ini`; another mod can use that filename independently. A
`dinput8.dll` supplied by another mod can coexist with this proxy, although mods
that patch the same game code still require compatibility testing. Only one
`winmm.dll` proxy can occupy the game directory.

## `bhd_player_config.ini` options

### `[PatchGroups]`

| Option | Default | Description |
| --- | :---: | --- |
| `PixelPerfectCrosshair` | `1` | Draws the crosshair at its native texture dimensions. |
| `SightAspectRatioCorrection` | `1` | Preserves the proportions and centered alignment of weapon sights, Aimpoints, glow, scope openings and reticles independently of HUD layout and FOV. |
| `RadarPSPLabels` | `1` | Shows Tactical Map letters on visible radar PSPs. |
| `RadarPSPLabelsExtended` | `1` | Shows letters above the compass ring, with distant bearings at 70% opacity. Requires RadarPSPLabels. |
| `RadarViewportFix` | `1` | Removes the FXAA border with software clipping, preserving the native circular radar mask. |
| `FriendlyTagsCrosshairFade` | `1` | Reduces friendly tag opacity near the crosshair (32 to 96 pixels at 1080p), respecting native distance fading. |
| `HUDAspectMode` | `5` | 5 adaptive (exact game resolution); 0 original stretched; 1 centered 4:3; 2 fixed 16:9; 3 fixed 21:9; 4 fixed 32:9. Lateral HUD groups are anchored within the selected ratio while overlay windows remain centered. Existing numeric values are unchanged; the legacy PreserveHUDAspectRatio setting is read when HUDAspectMode is absent. |
| `UseCorrectAspectFOV` | `1` (recommended) | Corrects the field of view for internal render resolutions wider than 4:3 without changing zoom, scopes, or special cameras. |
| `MouseScalingFix` | `1` (recommended) | Fixes rounding of small mouse movements, especially noticeable when using scoped weapons. |
| `MousescaleFix` | `1` (recommended) | Makes a bare `mousescale` query safe and preserves `mousescale N` changes across mission loads. |
| `AdaptiveScreenCenter` | `1` (recommended) | Uses the current game window's client center for cursor recentering and relative movement when the game uses its original mouse input routine. |
| `ScaleCursorClipToResolution` | `1` (recommended) | Uses the current resolution when confining the cursor instead of fixed 640x480 bounds. |
| `RestoreCursorClip` | `1` (recommended) | Uses the full game client area when the active game confines the cursor. Restores confinement after Alt+Tab and window or display changes while honoring explicit releases. Works independently of `RawMouseInput`. |
| `AllowHighResolutionFonts` | `1` (recommended) | Detects the atlas dimensions of each loaded FNT0 file independently, allowing stock and higher-resolution fonts to coexist. Does not create or replace font assets. |
| `ModelDetailMultiplier` | `1` | Original uses the in-game Object Detail setting; profiles `2`, `3`, and `4` scale the native High-detail LOD metric by 2x, 3x and 4x. Settings > Graphics & Performance > 3DI model detail. |
| `RawMouseInput` | `1` (recommended) | Uses Windows Raw Input for more reliable relative mouse input while preserving the game's sensitivity, inversion, and bindings. |
| `ParticleVertexWriteOnlyFix` | `1` (recommended) | Computes final billboard positions in CPU stack memory before writing the dynamic WRITEONLY vertex buffer. Preserves native transform dispatch, order and x87 translation. |
| `AudioVolumeFix` | `1` (recommended) | Preserves the balance of layered spatial sound effects, dialogue and rotor sounds at reduced volume. Leaves music and already-correct paths unchanged. |
| `SmoothAnimationBlendInterruptions` | `1` (recommended) | Preserves the current pose and root motion when an on-foot local-player movement blend is interrupted, while retaining native blend durations when adaptive duration is disabled. |
| `AdaptiveBlendDuration` | `1` (recommended) | Shortens interrupted blends according to the existing destination state weight. Requires `SmoothAnimationBlendInterruptions=1`. |
| `PreserveNativeMovementTaps` | `1` (recommended) | Preserves native movement and blend duration for isolated and consecutive taps from native idle to locomotion and back to idle of the same stance. Requires `SmoothAnimationBlendInterruptions=1`. |

#### Experimental

| Option | Default | Description |
| --- | :---: | --- |
| `BorderlessFullscreen` | `1` | Runs the game in a borderless window that covers the entire monitor; includes automatic gamma handling on supported displays. |
| `ForceDesktopResolution` | `1` | With `BorderlessFullscreen=1`, uses the monitor resolution as the internal render resolution. At `0`, the resolution selected in the game is stretched to fill the screen. Has no effect when borderless mode is disabled. |
| `HighFrequencyMenuCursor` | `1` | Updates the front-end menu cursor before each rendered frame. With RawMouseInput enabled and active, consumes isolated raw deltas at one client pixel per count; otherwise samples the Windows cursor. Native button handling and menu tick/animation frequency are retained. Best used with UnlockMenusFPS=1. Experimental; live focus/click validation pending. |
| `HighFrequencyCamera` | `0` | Applies Raw Input movement that arrived after the latest game update to the local first-person presentation camera. Requires `RawMouseInput=1`. |
| `IndependentCameraRotation` | `1` | Experimental on-foot first-person rotation shared by the renderer and the simulation. Requires `RawMouseInput=1` and takes precedence over `HighFrequencyCamera`. |
| `HighFrequencyCameraPosition` | `0` | Interpolates on-foot first-person camera XYZ to smooth static scenery while walking/strafing. Independent of Raw Input and mouse rotation. Adds up to one movement update of visual camera-position lag: 4 ms on the fast path or 16 ms on the slow path (62.5 Hz). |
| `HighFrequencyCameraPositionExtrapolation` | `1` | Predicts the first-person camera position using the last movement step. Takes precedence over `HighFrequencyCameraPosition`. |
| `HighFrequencyViewmodel` | `1` | Makes the local first-person weapon and hands follow the presentation camera, with interpolation of weapon-relative motion and bones. Requires either camera position option, or a camera rotation mode with `RawMouseInput=1`. |
| `CameraTelemetry` | `0` | Records both camera poses and the active adjustment path for each camera build by the main renderer. Works in Original, High frequency, and Independent. Restart the game. |
| `ParticleBufferUploadOptimization` | `1` | Experimental: stages particle vertices and indices in CPU memory and uploads them in larger batches, preserving material/draw order. |
| `ParticleBatchingOptimization` | `1` | Experimental: avoids material switches between consecutive particles with the same material mode and renderer material object. |
| `ParticleBatchingTelemetry` | `0` | Optional batching diagnostic counters; disable for normal gameplay and benchmarks. |
| `ParticleBufferUploadTelemetry` | `0` | Optional buffer-upload diagnostic counters; disable for normal gameplay and benchmarks. |
| `ParticleDepthSortOptimization` | `1` | Experimental: specializes individual particle sorting (8-byte records and 16-bit indices), preserving native partition and tie order. |
| `UnlockMenusFPS` | `1` | Removes the native menu frame limiter (nominal 62.5 FPS). The original multiplayer host frame limiter remains intact. Menu behavior remains to be validated at high FPS. |
| `RemotePlayerInterpolation` | `1` | Smooths the rendered movement of remote players on foot using a continuous timeline with a nominal 16 ms delay. Extrapolates for up to 10 ms when a simulation sample arrives late and spreads network corrections across four ticks. Independent of camera and Raw Input options. |
| `RemotePlayerAnimationInterpolation` | `1` | Blends the rendered skeletal poses of remote players on foot between consecutive game updates. Can run independently of `RemotePlayerInterpolation`. Adds up to one game update of pose delay (normally 16 ms). |
| `RemotePlayerInterpolationTelemetry` | `0` | Records remote movement, pose interpolation and network corrections to CSV for diagnostics. |

`AllowHighResolutionFonts` accepts square, 32-bit FNT0 pages of 256, 512, 1024,
2048 or 4096 pixels per side, with up to 16 equally sized pages per file. A
256x256 font can coexist with a 1024x1024 font. Detection uses the exact file
length reported by the game's loader for loose files and PFF resources; it runs
when a font loads, never while drawing text. Invalid tracked files are rejected.
Set the option to `0` and restart to retain the unmodified native font loader.

The supplied pixels are uploaded at their detected dimensions through the native
texture manager. Normalized UVs, reference width, spacing and logical text size
remain defined by the FNT. HD replacements must preserve those logical metrics
to retain the original layout. No vector fonts, sharpening, font substitution or
aspect-ratio correction are applied. The device's texture limits can reduce the
actual GPU texture resolution.

The native font loader also has an optional CPU drawing path which assumes a
256x256 pixel buffer. For HD files, the DLL stages a logical 256x256 mirror for
that path and redirects GPU uploads to the original HD pages. This avoids
misreading subsequent pages or changing CPU-buffer ownership. If an HD GPU upload
fails, the same logical mirror supplies a lower-resolution fallback. Original
256x256 FNTs use the original loading path without a staging copy.

See [dynamic FNT loading](docs/dynamic_fnt_loading.md) for format requirements,
implementation details and the automated/manual validation status.

`RawMouseInput` receives mouse packets on a dedicated message thread so movement
can reach presentation frames between the game's fixed simulation updates. Each
`WM_INPUT` event is read directly and then `GetRawInputBuffer` reads queued reports
in bounded batches. The buffered reader handles the different packet layout used
by a 32-bit game on 64-bit Windows (WOW64). Only relative movement uses Raw Input;
buttons, wheel and menu cursor coordinates keep the game's native Windows message
path. The registration neither captures activation clicks nor receives background
input, so other applications can be activated normally.
`HighFrequencyCamera` projects the game's native two-update mouse smoothing, then
uses the current sensitivity, vertical inversion, and scoped-view divisor. The
temporary visual angles are restored immediately after the camera is built; the
simulation consumes each movement once through its original path. The feature
currently applies to the local player in first person. Third-person, vehicle,
and spectator cameras retain their native behavior.

The **Camera rotation** selector offers Original, High frequency, and Independent
(experimental, default). Independent takes precedence if both INI keys are enabled.
For legacy configurations containing only `HighFrequencyCamera`, the explicit
legacy selection is preserved rather than automatically enabling Independent.
Independent rotation integrates Raw Input into a direction shared
by rendered frames and simulation ticks. It uses the standard horizontal and
vertical mouse bindings on foot and falls back to native rotation in other
contexts. Restart the game after switching modes.

Enable **Camera telemetry** under **Camera & Viewmodel** to compare modes. The
CSV is saved in `CameraTelemetry` next to the game executable. XYZ and angle
columns contain the game's raw fixed-point values. `position_applied` indicates
that the position adjustment ran successfully and can be set even when the
offset is zero. `rotation_path` identifies the path used for that sample.

Both camera position options use recent local movement samples and a continuous
high-resolution timeline aligned with the movement ticks. They adjust the
rendered camera position and preserve native eye-height and camera offsets.
Both position modes and Independent rotation support walking on map objects
such as ramps and platforms.
Both work independently of `RawMouseInput` and `HighFrequencyCamera`.

| Test mode | `HighFrequencyCameraPosition` | `HighFrequencyCameraPositionExtrapolation` |
| --- | :---: | :---: |
| Interpolation | `1` | `0` |
| Extrapolation (default) | `0` | `1` |
| Native camera movement | `0` | `0` |

Restart the game after switching modes. Interpolation targets one movement step
of visual delay, 4 ms on the fast path or 16 ms on the slow path. It can predict
up to 12 ms beyond the latest sample during a late update. Extrapolation targets
the current time and can predict up to 12 ms on the fast path or 28 ms on the
slow path. Both bound predicted displacement to 0.25 world units and reconcile
prediction errors over one movement step. Prediction can overshoot when you
stop, reverse direction or hit a wall. If both options are enabled, the game
uses extrapolation.

Pauses, the native special clock/start-delay state, focus loss, target/mount changes,
teleports, clock discontinuities and unobserved actor motion disable the applicable
presentation path or invalidate its motion history. Installation checks all
three hook locations before writing any of them.

`HighFrequencyViewmodel` combines the presentation camera with interpolated
weapon-relative motion and bone transforms in a private palette. Position
smoothing is shared with the weapon, including when raw mouse rotation is off.
History is rebased across position discontinuities. Weapon simulation, firing
and networking remain native.

#### Client-side default configuration

The following are the client-side sections of the shipped INI without comments. All three Aimpoint slots use their original appearance by default; the custom values are retained for later use. The server-side defaults are documented separately under [Server Side](#server-side).

```ini
[PatchGroups]
BorderlessFullscreen=1
ForceDesktopResolution=1
UseCorrectAspectFOV=1
HUDAspectMode=5
PixelPerfectCrosshair=1
SightAspectRatioCorrection=1
RadarPSPLabels=1
RadarPSPLabelsExtended=1
RadarViewportFix=1
FriendlyTagsCrosshairFade=1
AllowHighResolutionFonts=1
RawMouseInput=1
HighFrequencyMenuCursor=1
HighFrequencyCamera=0
IndependentCameraRotation=1
HighFrequencyCameraPosition=0
HighFrequencyCameraPositionExtrapolation=1
HighFrequencyViewmodel=1
CameraTelemetry=0
RemotePlayerInterpolation=1
RemotePlayerAnimationInterpolation=1
RemotePlayerInterpolationTelemetry=0
MouseScalingFix=1
MousescaleFix=1
AdaptiveScreenCenter=1
ScaleCursorClipToResolution=1
RestoreCursorClip=1
AudioVolumeFix=1
ModelDetailMultiplier=1
ParticleVertexWriteOnlyFix=1
ParticleDepthSortOptimization=1
ParticleBatchingOptimization=1
ParticleBatchingTelemetry=0
ParticleBufferUploadOptimization=1
ParticleBufferUploadTelemetry=0
UnlockMenusFPS=1
SmoothAnimationBlendInterruptions=1
AdaptiveBlendDuration=1
PreserveNativeMovementTaps=1

[Aimpoint]
Slot1Shape=0
Slot1Color=16711680
Slot1GlowColor=16711680
Slot1SizeTenthsPx=60
Slot1GlowIntensity=50
Slot1GlowSizePx=2
Slot2Shape=0
Slot2Color=16711680
Slot2GlowColor=16711680
Slot2SizeTenthsPx=60
Slot2GlowIntensity=50
Slot2GlowSizePx=3
Slot3Shape=0
Slot3Color=16711680
Slot3GlowColor=16711680
Slot3SizeTenthsPx=60
Slot3GlowIntensity=50
Slot3GlowSizePx=4
```

## Additional feature details

### Remote player interpolation and network correction smoothing

Remote position smoothing is render-only and independent of local camera settings.
It keeps eight completed simulation states per eligible on-foot remote player,
including players standing on 3DI map objects. Mounted players are excluded.
The playback target is nominally one 16 ms tick behind; late samples can be
extrapolated for up to 10 ms (20 world units/s maximum). Prediction reconciliation
uses a bounded visual offset of up to 0.25 world units decaying over 16 ms.

Network correction smoothing is integrated into `RemotePlayerInterpolation`
rather than a separate toggle. Packet corrections accumulate as vectors between
simulation ticks and are introduced over four nominal ticks (64 ms), with a
1.5-world-unit cap on the scheduled correction offset. Identity changes, skipped
ticks and discontinuities reset history. Native positions, collision, hitboxes
and networking are not changed by this rendering patch.

`RemotePlayerAnimationInterpolation` independently interpolates skeletal
poses. The native shadow pass is isolated from the position and animation
histories; shadows retain native rendering. Enable the optional
`RemotePlayerInterpolationTelemetry` for CSVs in `RemotePlayerTelemetry`
beside the game executable. See [remote interpolation telemetry](docs/RemotePlayerInterpolationTelemetry.md)
for diagnostic fields, current implementation and earlier revisions.

### 3DI model detail (LOD)

Select **3DI model detail** in Settings > Graphics & Performance:

| INI value | Profile | Effect |
| --- | --- | --- |
| `1` | Original (default) | Native Object Detail behavior; no LOD hook. |
| `2` | Extended | 2x the native High-detail LOD metric. |
| `3` | Very Extended | 3x the native High-detail LOD metric. |
| `4` | Maximum | 4x the native High-detail LOD metric. |

Extended profiles normalize the native Low/Medium/High detail factor before
scaling the positive metric used to select visual 3DI mesh detail. They patch
three rendering paths after the native minimum-visibility check, keeping more
detailed meshes visible farther away without changing that initial visibility
check. These are metric multipliers, not guaranteed multiples of physical
view distance. Invalid values fall back to Original. Higher profiles can
increase rendering cost; restart the game after switching and compare
performance in representative maps. All three signatures must match before
the hooks are installed. Runtime visual and performance validation is not
established by the source inspection alone.

### Diagnostics

Camera and remote-player telemetry write CSV files; particle batching and
buffer upload telemetry expose diagnostic counters. All four telemetry switches
are disabled by default. Enable only the capture needed for investigation,
restart the game, and disable it again before benchmarking.

## Server Side

### Bandwidth Saving Policy

The **Server Side** tab provides nine independent controls over the original
multiplayer host's bandwidth-saving mechanisms. These controls are intended
to relax legacy update restrictions and reduce uneven player prioritization,
while retaining the original network message format, simulation tick rate,
and negotiated transmission interval.

Only the server needs the DLL for these settings. Unmodified DFBHD 1.5.0.5
clients can benefit from the resulting updates, as demonstrated in the live
tests below. These controls are independent of client-side rendering,
interpolation, input and other quality-of-life features.

All nine settings default to the original game behavior. Select the desired
values in **Server Side > Bandwidth Saving Policy**, click **Apply**, and
restart the host. **Reset to Defaults** restores the native values in the
controls; click **Apply** to save them. Changes are stored only in the
`[BandwidthSavingPolicy]` INI section. Missing or invalid values fall back to
their native defaults.

#### Spatial & Contextual Prioritization

These settings control how the host ranks eligible remote players and
trajectory events. Disabling a priority removes that particular weighting
rather than disabling the transmission of updates.

| Setting | Original | Available adjustments | Effect |
| --- | --- | --- | --- |
| Distance-Based Priority | 100 to 0 over 1,000 world units | 75%, 50%, 25%, Disabled | Reduces the preference for nearby players. Disabled uses a constant distance weight of 100. |
| Angle-Based Priority | 2x to 8x | 75%, 50%, 25%, Disabled | Reduces view-direction weighting. Disabled uses 1x. |
| Occlusion-Based Priority | 3x | 2.5x, 2x, 1.5x, Disabled (1x) | Reduces the visibility-based preference. |
| Team-Based Priority | 1.5x | 1.25x, Disabled (1x) | Reduces the extra weight assigned to opposing-team players. |
| Trajectory Distance-Based Priority | 1024 to 0 | 75%, 50%, 25%, Disabled | Reduces the distance-based weighting of eligible trajectory events. Disabled uses a constant score of 1024; native exclusions remain. |

#### Update Budgets

These values limit the number of candidate entries examined for each
recipient per scheduled update cycle. They are not packet counts, guaranteed
deliveries or independent update frequencies.

| Setting | Original | Available expanded limits |
| --- | ---: | --- |
| Player Update Budget | 10 | 15, 20, 30, 40, 50 |
| World Entity Update Budget | 8 | 12, 16, 24, 32 |
| Trajectory Event Update Budget | 12 | 18, 24, 36, 48, 64 |

Extra messages are admitted only when the native packet and queue capacity
permit them, with reserves for normal traffic. Native buffer sizes,
serialization formats and scheduling are retained. Native world-entity
distance ordering is unchanged. The expanded limits are experimental ceilings,
not certified safe maxima.

#### Client-Requested Prioritization

| Setting | Original | Available adjustments |
| --- | ---: | --- |
| Client-Requested Priority Budget | 2 | Disabled (0), 1, 3, 4 |

This setting controls how many distinct eligible players can receive special
priority from client requests. **Disabled (0)** removes that preference, not
ordinary player updates. The rotating priority opportunity remains active.
A value of 4 allows more requested players to receive special priority; it
does not give all players equal priority.

For the most uniform ordinary player prioritization, disable the four spatial
and contextual player weights and client-requested priority, then select a
player budget sufficient for the number of eligible remote players. The
available budget and native eligibility rules still govern actual delivery.

#### Server-side INI configuration

The following are the shipped native defaults:

```ini
[BandwidthSavingPolicy]
DistancePriorityStrength=100
AnglePriorityStrength=100
OcclusionPriorityMultiplierX4=12
TeamPriorityMultiplierX4=6
TrajectoryPriorityStrength=100
PlayerUpdateBudget=10
WorldEntityUpdateBudget=8
TrajectoryEventUpdateBudget=12
ClientRequestedPriorityBudget=2
```

The three strength keys accept 100, 75, 50, 25 or 0. The occlusion multiplier
key accepts 12, 10, 8, 6 or 4; the team multiplier key accepts 6, 5 or 4.
These two keys store quarter units, while the GUI displays actual
multipliers. Budget keys accept the values listed above, including the
original defaults. Client-requested priority accepts 0 through 4.

#### Live multiplayer A/B validation

On December 15, 2026, the original server and the modified server were
tested using the same DFBHD 1.5.0.5 executable, with 13 active players
(12 remote recipients). Each session included five minutes of randomized
gameplay inputs and approximately 90 seconds of detailed packet inspection
from the same unmodified remote client. The modified configuration used
all five priority weights disabled, budgets of 50 / 32 / 64, and
Client-Requested Priority Budget set to 0.

| Metric | Original | Modified server | Change |
| --- | ---: | ---: | ---: |
| Server tick rate | 62.520 Hz | 62.459 Hz | Essentially unchanged |
| Client receive sequence rate | 20.83 Hz | 20.83 Hz | Essentially unchanged |
| Remote players updated per packet | 10 | 12 | +20% |
| Packets containing all 12 remote players | 0% | 100% | +100 percentage points |
| Mean update frequency per remote player | 17.36 Hz | 20.83 Hz | +20% |
| Lowest observed individual update frequency | 3.53 Hz | 20.83 Hz | 5.90x |
| Mean world updates per packet | 1.33 | 5.00 | +275% |
| Mean game packet size | 344.42 bytes | 494.24 bytes | +43.50% |
| Median client receive rate | 7.15 kB/s | 10.45 kB/s | +46.05% |
| Aggregate server outbound game data | 89.25 kB/s | 120.75 kB/s | +35.30% |
| Peak sampled remote queue occupancy | 19/1024 | 26/1024 | 1.86% to 2.54% |
| Observed receive sequence skips | 0 | 0 | None observed |
| Observed disconnects | 0 | 0 | None observed |

All 1,875 parsed packets from the modified session contained updates for
each of the 12 remote players, while all 1,876 original-session packets
contained exactly 10. Every remote player in the modified session was
updated at approximately 20.83 Hz during that window. The slowest observed
original player stream averaged 3.53 Hz (approximately 283 ms between
updates), compared with approximately 48 ms for every modified player
stream. These intervals describe update frequency, not network latency.

The client received approximately 3.75 times as many world-entity messages
per packet. Earlier server-side diagnostics also confirmed admissions
beyond the original world and player budgets. The additional median
client-side game-data cost was approximately 3.29 kB/s.

#### Validation scope and limitations

The results establish original-client compatibility and expanded player and
world update delivery for the tested 13-player scenario. They do not certify
every setting independently or the maximum configured budgets. Neither A/B
session exceeded the original trajectory limit of 12 events per cycle;
the largest observed trajectory message counts per packet were 3 in the
original session and 2 in the modified session.

Gameplay activity and exact sampling windows differed between runs. Server
bandwidth and queue values come from separate 20-second samples, and CPU
activity was not fully matched. Reported bandwidth excludes protocol
overhead. Receive sequence and framing checks are not a wire-level packet
loss, retransmission or fragmentation audit. Higher-population and prolonged
stress testing, individual intermediate settings, controlled CPU comparisons
and trajectory-budget expansion remain open.

For implementation details and complete validation evidence, see the
[technical audit](docs/BandwidthSavingPolicyTechnicalAudit.md),
[spatial priorities](docs/BandwidthSavingPolicySpatialPrioritization.md),
[update budgets](docs/BandwidthSavingPolicyUpdateBudgets.md),
[client-requested priority](docs/BandwidthSavingPolicyClientRequestedPrioritization.md)
and [runtime validation and A/B comparison](docs/BandwidthSavingPolicyRuntimeValidation.md).

## Building

The project must be built as a 32-bit Windows DLL. With MinGW:

```sh
cmake -S . -B build -DCMAKE_TOOLCHAIN_FILE=mingw32-toolchain.cmake
cmake --build build
```

Alternatively, with Visual Studio 2022 and the C++ desktop toolchain:

```sh
cmake -S . -B build -G "Visual Studio 17 2022" -A Win32
cmake --build build --config Release
ctest --test-dir build -C Release --output-on-failure
```

The build produces `winmm.dll` and `BHD Player Config.exe`. Multi-configuration generators place them in a configuration-specific subdirectory. CMake also copies
`bhd_player_config.ini` into the build directory. A 64-bit build is rejected because
`dfbhd.exe` is 32-bit.

Run the regression suite with:

```sh
ctest --test-dir build --output-on-failure
```

The WinMM integration test imports the SDK's multimedia API normally and verifies
that the loader selects the built proxy. It checks all 193 named/ordinal exports,
concurrent clock calls, the game's nine WinMM APIs, timer callbacks and additional
wave/multimedia file calls against the system library. Run the math tests in
Debug to keep their assertions enabled.

## Compatibility

Before applying each modification, the DLL verifies the expected bytes in the executable. If the `dfbhd.exe` version is incompatible, the affected modification is not applied.

Patch initialization runs once from the supported game's verified startup
`timeGetTime`/`timeGetDevCaps` call sites (`0x00569F7A`/`0x00569FC5` return
addresses). Calls made by other DLLs during loading only forward to native
WinMM. `DllMain` performs no library loading, patch installation or thread waits.
An executable with different startup call sites needs explicit compatibility
support before these patches can initialize. No executable modification is
required for the supported version, which imports `WINMM.dll` directly.


## Technical notes

### Particle batching optimization (experimental)

Set `ParticleBatchingOptimization=1` in `[PatchGroups]` or use Graphics & Performance.
Stage 1 replaces the pointer-only material comparison in all three native particle
quad builders (0x00554BA4, 0x0055ACF1, 0x0055B7AE). Consecutive distinct
particle material descriptors are treated as equivalent only when their original
mode and non-null renderer material pointer match. The original draw order,
particle geometry, texture selection and native sort are retained. Debug bounds
rendering, null materials and non-equivalent materials use the native path.
No changes are made to the vertex transform hooks. This stage does not yet
cache DirectX states or decouple buffer locks from actual material changes.
For diagnostics, set `ParticleBatchingTelemetry=1` before starting the game.
It exposes a process-local named mapping `Local\BHDParticleBatching_<pid>`
with five little-endian 32-bit fields: magic (0x31425450), version (1),
candidates, merged and rejected. Counts include only pointer-different comparisons.
Telemetry is off by default. In-game performance and visual validation remain pending.

### Particle depth sort optimization (experimental)

Set `ParticleDepthSortOptimization=1` in `[PatchGroups]` or use Graphics & Performance.
The individual transparent-particle sort call at 0x005511F5 uses a specialized
8-byte depth/group record and 2-byte index swap, with inline SSE comparisons.
It preserves the native alternating-pivot partition and exact tie permutation;
nonfinite and subnormal depth values fall back to the original x87 sorter.
The separate effect-group sort remains native. Independent of the vertex
write-only fix. Default: on. Differential tests against the original x86
machine code passed; in-game FPS and visual validation remain pending.

### Particle vertex buffer write-only fix

Set `ParticleVertexWriteOnlyFix=1` in `[PatchGroups]` or use Graphics & Performance.
The native particle renderers (0x00554960, 0x0055AAD0 and 0x0055B3C0) transform
each quad corner into a write-only dynamic vertex buffer and then read its
coordinates for translation. The patch redirects the four transform calls in
each path to a stack scratch vector and writes the final positions once,
retaining the original transform dispatch, x87 addition and path-specific
register reloads. It does not change particle density, ordering, materials, UVs,
colors, indices, or simulation. All three code signatures are checked before
any patch is installed. Default: on. The first path showed a measurable FPS
benefit in a user benchmark; the two additional paths require runtime validation.

### Smooth animation blend interruptions

Set `SmoothAnimationBlendInterruptions=1` in `[PatchGroups]` or enable the
Movement checkbox in BHD Player Config before launching the game. Default: on.
For supported on-foot local-player locomotion blends, interrupted transitions
capture the current raw BAD pose and five root-motion/collision-bound values
instead of restarting from the old primary animation. Target animation events
and movement integration are unchanged. Native durations remain unchanged
when adaptive blend duration is disabled. The fix covers
all eight directions in standing run/walk, crouched and prone locomotion,
standing/crouched/prone idles, both alternate forward runs (0x64/0x65),
left/right rolls (0x5F/0x60) and jump start/loop (0x72/0x73).
Native roll rotation, jump physics and queued animation completion remain
handled by the game. Remote players, vehicles and unsupported animation
layouts retain native behavior.
The DLL checks x86 call sites and native function signatures before patching.
This option changes real movement. Test offline first and use consistently in
multiplayer only with the server/community's approval.

### Adaptive blend duration

Set `AdaptiveBlendDuration=1` in `[PatchGroups]` or use the Movement checkbox.
Requires `SmoothAnimationBlendInterruptions=1`; otherwise it has no effect.
For a successfully captured interruption, the native 9- or 13-tick duration
is multiplied by (1 - existing destination-state weight), rounded to the
nearest tick and clamped to at least one tick. Both standing idle variants
(IDs 1 and 2) contribute to the same duration calculation, preventing a short
movement tap from restarting a full-duration blend solely because the idle
variant changed. The actual animations and captured pose/root motion are
unchanged. Other states remain independent. Normal transitions and unknown
state histories retain their native duration. Default: on when the parent fix
is enabled. Test offline first.

### Preserve native movement taps

Set `PreserveNativeMovementTaps=1` in `[PatchGroups]` or enable the
Movement checkbox (default: on). If a player starts moving from idle and
returns to idle of the same stance before the initial blend completes,
both interruption fixes are bypassed for that return. Consecutive taps
also retain native behavior when the preceding idle-to-idle blend is
still active: the next departure preserves the original idle primary.
This requires known native idle provenance with no frozen movement
snapshot or residual movement source. The native primary track, root motion,
pose, and nominal duration are retained. No fixed time threshold is used.
Direct changes between movement directions, stance changes, rolls and jumps
retain the existing behavior. Setting this
option to 0 restores the previous blend-fix behavior. It has no effect when
`SmoothAnimationBlendInterruptions=0`.


### Particle buffer upload optimization (experimental)

`ParticleBufferUploadOptimization=1` replaces the buffer acquisition and material-switch callsites only during the two native sorted particle projection passes. Original quad builders and the existing depth sort still produce the geometry. CPU staging collects native absolute vertex/index ranges and an ordered sequence of material changes and draws. At the end of each pass or before recycling the 10,000-quad ring, the accumulated range is uploaded with one discard lock/unlock per buffer; native material application and draw state are replayed in the original order. No texture regrouping, particle removal or draw sorting is introduced. Zero-quad flush state changes are retained. Unknown emitter types, debug bounds, unsupported layout and inactive sessions use the native path. A failed bulk upload retries individual draw ranges; unsuccessful retries cannot safely submit geometry. The optional `ParticleBufferUploadTelemetry=1` exposes a named mapping Local\BHDParticleBufferUpload_<pid> (8 little-endian 32-bit fields: magic 0x31554250, version 1, optimized projections, native fallbacks, successful uploads, draws, zero-quad flushes, failed bulk uploads). Disable telemetry for clean performance comparisons. The experimental path has passed mocked Direct3D call-order and byte-copy tests, not yet a live driver or visual benchmark.


### Aimpoint

The Aimpoint tab customizes the CAR15 and CAR15/M203 sight reticle, separately from the standard crosshair. Select one of the three native slots, then choose Original or a custom Dot, Circle, Cross, Diamond, Square or Triangle. Custom shapes support independent Shape Color and Glow Color (RGB), glow intensity (0-100%), glow size (0-64 logical pixels of halo reach), and reticle size (0.5-24.0 logical pixels in 0.1 px steps; arrow keys move by one step). Original always renders the stock texture and disables all visual customization controls; previous custom values are retained when switching back to a custom shape. The native Aimpoint Brightness binding cycles all three slots. Older INI files can keep their per-slot settings. The obsolete Slots key is ignored. The original sight body, glass and textures are retained; G36 remains native. Apply writes the [Aimpoint] section of the INI; restart the game. The preview composites the original sight artwork over the Crosshair background and approximates the native additive/multiply blending.

The `[Aimpoint]` keys use the prefix `Slot1`, `Slot2` or `Slot3`:

| Suffix | Accepted values |
| --- | --- |
| `Shape` | 0 Original, 1 Dot, 2 Circle, 3 Cross, 4 Diamond, 5 Square, 6 Triangle. |
| `Color`, `GlowColor` | Decimal 24-bit RGB (0-16777215); red is 16711680. |
| `SizeTenthsPx` | 5-240 (0.5-24.0 logical pixels). |
| `GlowIntensity` | 0-100 percent. |
| `GlowSizePx` | 0-64 logical pixels. |

Legacy `Size`, `Glow` and `GlowSize` keys are migrated when their replacements are absent. Missing `GlowColor` inherits the shape color.

### Sight aspect ratio correction

`SightAspectRatioCorrection` (default `1`) preserves the 4:3-authored proportions and centered alignment of weapon sight layers (including iron sights, native and custom Aimpoints, glow and optical housings) and the procedural telescopic scope opening and reticle. It does not change PixelPerfectCrosshair, HUD aspect ratio, camera FOV or binocular/night-vision fullscreen effects. Custom Aimpoint textures retain their selected logical dimensions; disabling the option restores the native separate horizontal/vertical scaling. Native 4:3 textured sight coordinates are unchanged. The outer scope mask retains its native coverage.
