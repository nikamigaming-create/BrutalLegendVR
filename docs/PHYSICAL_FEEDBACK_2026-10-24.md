# Native VR interaction validation — 24 October 2026

Development work, not whole-game acceptance. The requested target is Meta at
90 Hz. The installed **Meta XR Simulator v207.1** was used with its Quest 3
profile and a per-launch 90 Hz configuration. The system runtime was not changed.
Simulator results do not establish physical vibration strength or comfort.

## Update, 23 December 2026: combat feel

This supersedes the axe-stroke, inertia, button-attack and ribbon-default
statements below.

- `AxeSwing` replaces the travel/recovery detector. It needs blade speed, blade
  travel and hand travel; flicks, wind-ups and slow waving are rejected, and a
  reversal starts the next blow without a pause.
- `AxeWeight` makes the rendered hands and axe trail the controllers, bounded and
  without overshoot. A second hand steadies it. Detection reads raw controllers.
- Native rumble that rises within 700 ms of an attack is treated as contact: the
  axe holds briefly and both gripping hands pulse. It is inferred, so damage taken
  in that window can also trigger it.
- Button attacks keep tracked arms unless `button_attack_animation` is on.
- The launcher now enables the tracked ribbon root; `blade_trails` turns it off.
- Checked with synthetic motion and the offline rig test only. Heft, vibration
  strength and trail appearance have **not** been judged in a headset or game run.

## Implemented

- Right shoulder selects the axe; left shoulder selects the guitar. A fresh grip
  in the socket followed by a forward pull draws it; release back at the matching
  shoulder stows it. Hysteresis and tracking-loss release gates prevent accidental
  draws. Shoulder gestures are excluded from attacks and modal/vehicle controls.
- Interaction deltas use the performance counter. The coarse millisecond clock
  repeated at 90 Hz and falsely reset shoulder grabs and swing history.
- Axe strokes require travel, speed and recovery. Native gameplay still owns
  hit detection, damage and impact rumble. This does not add physical inertia or
  a new collision solver.
- Socket entry, grab, draw, stow, strokes and wheel acceptance have distinct
  bounded haptic cues; native impact rumble is retained. Palm instructions show
  selection, not an unsupported claim that a locked campaign weapon is equipped.
- **Guitar audio is native only.** The host plucked-string synthesizer, its MIDI
  events and its jam-volume setting have been removed. Physical strokes route
  to native guitar attacks or timed solo notes. Native context, rhythm rules and
  campaign locks decide the result and its sound. Fretting alone adds no sound.
- The guitar wheel requires deliberate confirmation, debounces held triggers,
  bounds the accept pulse, and requires a fingertip approach before touch selection.
- A sayings wheel uses eight locally imported original Eddie recordings. Hold
  both stick clicks, release, choose with the radial stick and confirm. It consumes
  gameplay input while open and through release. Cached wedge labels, full-quote
  captions and current binding hints avoid long-text overlap.
- Body heading remains continuous through vertical gaze. Native head removal now
  includes Neck1 because the owned face/beard contain mixed head/neck weights.
  Original skin matrices are restored after the stereo render pair.
- Finger contact starts from the owned neutral hierarchy beneath the tracked
  wrist, so support/fretting fits cannot compound an already curled pose. Thumb
  knuckles hinge in their anatomical plane; all three joints have total-angle
  bounds. Touch state cannot reopen a fully squeezed thumb. Empty left-hand
  curl uses a controller grip; guitar contact is fitted only at the neck.
- Profiling files are bounded; the analyzer reports 90 Hz budget overruns,
  percentiles, repeated game frames and explicit on-foot/driving coverage.

## Checks and limits

| Area | Evidence / status |
| --- | --- |
| Build and protocol | x86 hook and x64 host build; host self-test passes |
| Physical interactions | 295 shoulder/swing/haptic/sayings checks pass; rig test includes 663 extreme-gaze poses, actual owned rig attachments and swept guitar strokes |
| Native routing | Owned executable input tests pass for all 51 native actions, physical solo edges/releases, scripted locks, tracking loss and modal suppression |
| Settings and analyzer | 14 Python tests plus four subtests pass after synthesizer removal |
| Shoulder and guitar pixels | Normal Continue in `meta-native-gameplay`: native axe and guitar interactions trigger their pickup cinematics. Right-shoulder draw shows the owned axe in the tracked right hand; left-shoulder draw publishes weapon 2 and shows the guitar. Full weapon-contact motion, combat and solo-success proof remain open |
| Sayings | Meta composed-eye images show the revised wheel; earlier endpoint audio capture matches two owned voice recordings. All eight visual selections and all gameplay contexts are not yet accepted |
| Thumbs | Absolute contact fitting replaces stacked grip bends; thumb knuckles use a bend plane and total joint limits, preserving local lengths/scales. Empty left hand no longer uses the guitar grip. Owned-rig tests cover 126 squeeze samples and 40 repeated contact fits; Meta final-eye open/partial/full grips and wrist rotations reviewed. Full campaign weapon-contact motion acceptance remains open |
| Recenter | Meta staggered Menu/right-click chord increments recenter once and leaves Continue unselected; native single-input taps are deferred/replayed |
| Looking straight down | **Fail.** Closing mixed neck/head vertices removes the open fold, but leaves a visibly pinched neck surface. No artifact-free claim |
| Combat effects | **Unproven.** Experimental tracked ribbon-root path remains opt-in. Complete attacks, historical trails, particles and guitar effects need final-eye motion review |
| Driving | Valid bounded native checkpoint proof in `meta-gpu-driving`: 180 occupied Deuce samples, 299.27 m over 40.37 s. Earlier forced Courtyard runs remain invalid. Full campaign and exit/re-entry acceptance remain open |
| 90 Hz | Near target in the bounded GPU driving proof: 89.95 native FPS, 90.00 host FPS, 89.93 fresh images/s; 3 repeated images in 3,633 submissions. Native p95/p99/worst 14.81/16.40/18.91 ms still exceed the 11.11 ms deadline. Whole-game acceptance remains open |

An earlier on-foot smoke sample (`meta-smoke-fixes`, 20 seconds) reports
60.08 native FPS, 89.84 host FPS and 59.51 fresh displayed game FPS. Mean native
frame time is 16.645 ms. Direct publication into an unpublished CPU mailbox slot
removes the redundant complete-pair copy; pair publication averages about
0.001 ms. Readback and conversion remain significant. The GPU HDR conversion
passes an exhaustive 65,536-pattern test with zero byte error, but this scene
uses X8R8G8B8: it does not exercise the HDR conversion path.

The invalid Courtyard New Game fixture reaches a real mounted Deuce but skips
the required native loading cleanup (see investigation below). `meta-final-smoke` restores the normal game timing setting
and measures 692 native driving samples over 20.051 seconds: 34.51 Presents/s,
19.20 new stereo game frames/s; native frame p95/p99 57.757/61.396 ms. The matching
host sample is 89.55 FPS and 18.65 fresh game frames/s. An earlier temporary
`syncFrameRate=false` diagnostic was similarly slow and was removed. These
short samples include an unfinished loading transition and cannot qualify
ordinary driving performance. They are not whole-game benchmarks. Inclusive timing scopes overlap and must not be added together.

High-resolution Present pacing avoids coarse Sleep(1) overshoot. Native samples
now classify on-foot/driving from the successfully published render owner.
Diagnostic screenshots use separate scratch pixels and cannot invalidate a
pending stereo mailbox slot. These changes do not establish sustained 90 Hz.

The first native-audio-only endpoint recordings were entirely silent: Windows
had muted Brütal Legend's session. Explicitly unmuting only the game's session
restored output (session meter peak 0.56; a subsequent 12-second endpoint capture
has nonzero RMS 0.0069). `blvr_audio_probe.exe PID --unmute` is an explicit repair;
the probe remains read-only without that flag. The host does not automatically
override mute preferences. Endpoint recordings include native ambience and music,
so this is not isolation or perceptual acceptance of every guitar effect.

Private evidence is under `outputs/physical-feedback/`. Current relevant runs:
`meta-batch` contains the combined implementation smoke; `meta-smoke-fixes`
contains on-foot timing; `meta-combat-driving` and `meta-final-smoke` contain
native mounted driving proof and timing. `meta-thumb-final` contains the final
thumb/contact build's composed-eye grip steps and wrist rotations. Each run
records exact binary/runtime hashes, operator commands and per-launch settings.
The last thumb-only build does not constitute a new driving benchmark.

Earlier `meta-native-audio` contains bounded endpoint recordings and
`wheel-composed` contains final-eye videos and voice-audio correlation. Cinematic
screenshots do not prove on-foot rig acceptance; intermediate screenshots do not
prove composed UI. Final-eye stills alone do not prove continuous temporal parity.

Retail meshes, textures and voice recordings remain local and excluded from Git.
The sayings importer records bank/string provenance and needs the user's owned
English game installation. Test sessions restore the player's save bytes.
The full smoke sessions were stopped and all 19 backed-up save/configuration
files were verified restored byte for byte, including nested save directories. Automatic approval review blocked deletion of
superseded test captures; those files remain in task scratch.

The final thumb smoke was also stopped: all 19 saved files restored, no extra
save files created, and no task-owned simulator/game/host processes left alive.
Earlier thumb-only host SHA-256: `c8559248cc0965df97b79896f3e85880aabcf70f9f49b11fc488cae85bbc9f4f`.
Earlier thumb-only hook SHA-256: `180044f687f09842b2406ac84925396006c3676308fd4706fa0b10d41c48b41b`.

Remaining acceptance: finish the neck geometry, validate all combat VFX and
guitar actions in motion, complete native solos and stable vehicle transitions, resolve the measured
driving slowdown, then collect sustained 90 Hz coverage in representative
gameplay. The user-requested AAA/all-aspects gate remains open.


### Loading-screen investigation and final HUD direction

The user's final direction supersedes the brief world-space HUD experiment:
no floating or face-attached gameplay HUD. Status is normally hidden, revealed
by a deliberate left-forearm glance with 150 ms dwell and hysteresis. Necessary
notifications and opened menus remain on the left arm/palm. Guitar interactions
remain on the instrument. The world-space HUD experiment was removed.

The forced New Game `INTRO_START='Courtyard'` fixture bypasses the owned opening
mission's `app.StopCustomLoadScreen()` cleanup. Read-only native observations
showed custom loading-monitor state 2 and frontend busy=1 while the mounted
scene was already rendering. Disabling only the automatic loading monitor did
not end this explicit custom loading movie. These earlier driving samples are
invalid as ordinary driving acceptance: the loading transition never completed.
The temporary timer-resolution experiment did not improve that state and was
removed. No such configuration change ships.

`meta-ui-owned` uses normal Continue. Native loading-monitor state reaches 0,
frontend busy reaches 0, and the opening reaches playable movement. Composed
eye captures show no stale loading panel. Native Pause appears on the left side;
its display and a left-arm prompt were observed with a raised controller. This
is not acceptance of every HUD or guitar menu. An intermediate source-capture
experiment blanked the frontend and was repaired before this run.

Gameplay UI capture now accepts only the verified scene-compositor call site
(RVA 0x2fa074), excluding loading/saving movies that share the Flash renderer.
It renders into an isolated alpha-capable target, captures before the native
Flash finish stage, and restores/copies the native target for the subsequent
retail composite. Native content is never reconstructed by black color-keying.
Target resources are released on device reset. Host self-test and rig/UI
self-test pass; further live menu and transition coverage remains required.

The native world and loading renderer can Present on different threads. Only
the recently publishing world thread advances VR pose/capture/pacing while it
is active; ordinary frontend fallback resumes when that owner expires. Present
timing is now thread-local. The ownership/handoff regression test passes.


### Native progression and arm-menu follow-up

`meta-native-gameplay` uses normal Continue and native controller movement,
including the altar stairs. The axe and guitar pickups complete through their
owned interactions and cinematics. Final-eye stills show the right-shoulder axe
and left-shoulder guitar selection. No mission-state, position or collision
writes were used. This is not continuous combat or solo acceptance.

The valid 60-second on-foot combat-area tail reports 44.41 native FPS,
67.76 host FPS and 43.68 fresh displayed game FPS. Native frame p95 is 34.027 ms.
The 90 Hz gate still fails. This supersedes the earlier empty-area sample as
the newest valid gameplay timing; it does not constitute a whole-game benchmark.
The audio recorder could not find a render endpoint session owned by this game
PID, produced no WAV, and supplies no audio acceptance for this run.

An active tutorial card incorrectly forced `UiQuad` even when the producer
supplied `WorldStereo`. The host now preserves the producer's presentation route
and draws that card through the left-arm overlay. Cinematic-origin tutorials
still need separate coverage. Reference-space resets and session stops clear
the arm-glance latch. The arm remains hidden until a fresh valid dwell.

Native pause combines top controls with distant objective text. A single crop
shrunk the controls to fit their combined desktop height. Large transparent
vertical gaps now separate complete content bands; all bands remain on the
left-palm attachment and retain native aspect. Regression coverage includes
preserving both the controls and objectives, readable control width, both-eye
frustum containment, and fresh dwell after reset. Host self-test passes.

`meta-left-arm-final` confirmed the paused world, raised left palm, native menu
and objective text in the composed image before the crop improvement. The next
`meta-left-arm-readable` run tests the improved crop. Sequential eye captures
are stills, not continuous stereo motion acceptance. All completed runs in this
follow-up restored all 19 backed-up save/configuration files byte for byte.

### Left-arm idle and navigation verification

`meta-pause-retention` exposed a second native idle behavior: after about 14.8
seconds in this run, the pause navigation slides upward before disappearing.
Brightness and horizontal coverage alone accepted a partially clipped row.
The replacement check requires sufficient occupied rows and vertical extent;
the sampled last accepted image contains both complete navigation rows. The
host retains that image together with its crop only while current, coherent
native metadata reports Pause for the same process, epoch and dimensions.
Reference/session resets and leaving Pause invalidate retention. A regression
case rejects the sliding fragment. Fresh x64 build and host self-test pass.

`meta-arm-final` verifies the resulting host in Meta XR Simulator:

- Normal Continue finishes its native opening and reaches state 0, busy 0.
- Both composed eyes show complete pause controls and objectives on the left
  palm after 40 seconds idle, with the game world still visible.
- Menu closes Pause (state 0), removes the panel, and reopens it (state 2).
- Native stick navigation selects Options. A opens Options and its Display
  submenu; both update the arm panel. No settings were changed.
- Translating the left hand moves the submenu with it. Three B presses return
  through Options and Pause to gameplay. Both final eye stills show no HUD
  after lowering the arm.
- The bounded session exited and verified restoration of all 19 save/config
  files. These sequential eye stills do not establish continuous stereo-motion
  quality, every menu, physical readability, or 90 Hz performance.

Verified host SHA-256:
`425b192c0d928635458ff8b079311ab3ade7f74a2ea86af8c0331db133c3e46c`.
Hook SHA-256:
`11c41c2738a91fcdac0ea6b0971c15195c5a522fd85e2d0511c68f506ac5f831`.
The cinematic-origin tutorial route, neck/skin artifact, full combat effects,
audio acceptance and whole-game/car 90 Hz gates remain open. This arm-menu
verification is not a completed-game or headset-readiness claim.


### Cinematic prompts, collar geometry and pacing investigation

The owned tutorial callback can keep a cinematic registered while it waits for
input. `VrPrompts_IsTutorialActive` now lets the VR presentation render that
waiting state in stereo. The native cinematic registry and game pause behavior
are unchanged. The postprocess letterbox opacity at renderer postprocess +0x1a0
is saved, suppressed only for that tutorial draw, then restored. Both native
black-bar draws are guarded by this value at retail RVA 0x2dcddd. The left-palm
card is 0.70 m wide with a 0.30 m stand-off; the original text is retained.
`meta-collar-prompt` showed a fitting card in both eyes without black bars, but
the left hand's visibility during the tutorial still needs acceptance.

`first_person_geometry` is an opt-in owned-resource experiment, scoped to the
exact edited player snapshot (native render RVA 0x333e80) and exact source
vertex/index hashes. It skips wholly hidden head subsets, preserves unrelated
hands/materials, reskins mixed collar weights to SpineTop, and closes the
clipped neck surface. Private geometry is generated locally, never bundled.
Earlier cuts at SpineTop closed the chest V seam instead of the neck tube;
those runs failed visual acceptance. The current importer rejects a cap smaller
than 0.015 square meters and closes only measured collar gaps below 10 cm.
Three synthetic tests cover connected unweighted collar edges, watertight cap
edges, outward winding, unchanged disconnected hand geometry, and rejection of
absent/tiny intersections. The private importer currently emits 62 records for
the owned avatar variants. Setup/launcher integration remains pending visual
acceptance.

The 10 cm gameplay near plane also cut into the collar during downward gaze.
It is now 2 cm (`blvr_rig::NearClipMeters`). `meta-near-depth` removes the large
world-visible opening at steep downward gaze; the collar surface still needs
final appearance and motion checks. All completed sessions through this run
restored all 19 saved/configuration files byte for byte.

CPU mailbox upload now copies a coherent slot directly into a pending pair of
D3D11 dynamic textures. Both eyes are committed only after the source sequence
and transaction remain stable; a torn write retains the previous complete pair.
The host pixel transport self-test passes. A separate SSE streaming-copy
candidate was rejected: with the game stopped it cost 0.679 ms per eye versus
0.520 ms for ordinary copying. Its source was removed, not enabled in capture.
Legacy D3D9 also rejected a caller-owned system-memory texture with INVALIDCALL;
no switch to D3D9Ex or changes to managed resources were shipped.

Valid timing windows (loading=0, frontend=0, busy=0, no tutorial/cinematic
throughout) still fail the 90 Hz gate:

- `meta-collar-corrected/combat-window.json`: 45 seconds of trigger-driven axe
  actions near a wall, 57.31 native FPS, p95 25.965 ms; host 73.56 FPS and 50.72
  fresh game frames/s. This is not proof of enemy hit effects or driving.
- `meta-near-depth/standing-window.json`: 30 seconds at the native opening
  start, 65.93 native FPS, p95 19.903 ms; host 90.00 FPS but only 61.08 fresh
  game frames/s. Headset refresh alone is not gameplay throughput.

Opt-in native import wait profiling found render-thread wait RVA 0x2d6b07
spending about 6.8 ms per frame in its 10 ms semaphore wait during that standing
window. A candidate (`BLVR_XR_RENDER_WAIT=1`) polls only this exact queue call
when that same thread has successfully paced a live XR world frame within
50 ms. Other callers, requested timeouts, loading, cinematics, missing pacing,
and stale ownership retain native waits. Queue consumption and simulation
updates are unchanged. Unit tests cover that boundary. `meta-queue-pacing` is
the current simulator experiment; it is not yet an accepted/default change.


### Host-synchronized pacing and native driving fixture follow-up

`meta-queue-pacing` completed and restored all 19 save/config files. Its valid
30-second opening window measured 89.86 native FPS (p95 11.481 ms) and 87.61
fresh game frames/s at the 90 Hz host. A 41.94-second attack window measured
88.70 native FPS (p95 12.338 ms), host 89.95 FPS / 83.27 fresh frames/s. Three
initial druids disappeared from the live target set during attacks; the later
part of the window attacks without an in-range target. This is not complete
contact-effects acceptance.

`BLVR_HOST_FRAME_PACING=1` adds a named auto-reset notification after the host
commits the matching rig slot and pose mailbox. The game accepts a new validated
epoch/frame before stereo rendering, waits at most 22 ms if that publication was
already consumed, and falls back to its existing Present limiter when the
producer/event is unavailable. The event never substitutes for sequence or
identity validation. The source image/rig/UI histories retain their exact joins.
A restarted producer may restart its frame counter only with a new epoch.
Duplicate, backward, missing and invalid publications fail the pacing guard.
Both builds, the host self-test, and the presentation guard tests pass.

`meta-host-pacing` measured 90.00 native FPS and 89.67 fresh frames/s at a 90.01
FPS host in its matched valid 30-second opening window. Native p95 was 14.130 ms;
host p95 was 12.483 ms. Its valid attack window measured 89.62 native FPS and
88.34 fresh frames/s, with spikes up to 29.979 ms at the host. These remain
incomplete 90 Hz acceptance results, not a whole-game pass. All 19 saves/configs
were restored at exit. One test command hit a Windows file-replacement sharing
race after pressing Menu; the runner command writer now retries the replace and
the held button was released. The standing timing window predates that error.

The collar cap no longer interpolates UVs across disconnected atlas charts.
The first single-texel candidate selected a black atlas border and failed visual
review. The next candidate selects the brightest owned cut-boundary skin sample;
it is still under visual review. Four geometry tests pass, including avoiding
interpolation across disconnected atlas charts. The cache is still private and
opt-in, with 62 records / 603078 bytes.

During a cinematic tutorial the exact rendered publication reports both tracked
palms at plausible head-relative positions, yet the arm is missing in the image.
The current camera candidate applies headset culling bounds at the verified main
world collection callback even when the paused tutorial retains a cinematic
camera distinct from the chase camera. It remains scoped to an active owned
card and that exact callback; visual confirmation is pending.

A read-only audit found the preserved native autosave at
`artifacts/save-car-progress-before-replay-20260926-1227`: its active mission is
`P1_010_DriveToBridge`. Normal Continue with that unmodified save reaches a
reciprocally occupied `DeuceWithDruidOphelia`, frontend=0, busy=0, loading=0 and
no cinematic. `meta-native-driving` now uses this fixture instead of the invalid
forced Courtyard New Game route. No native progress or unlock data was edited.


### Driving and render-pass follow-up

The unmodified DriveToBridge fixture produced 180 valid driving samples over
40.4 seconds: frontend=0, busy=0, loading=0, no tutorial/cinematic, reciprocal
occupied DeuceWithDruidOphelia, 327.36 m displacement. `meta-native-driving`
measured 84.23 game FPS (p95 16.863 ms), 89.93 host FPS and 82.63 fresh stereo
frames/s. This fails the 90 Hz target. All 19 saves/configs were restored.

A repeat (`meta-deferred-driving`) measured 88.06 game FPS / 86.05 fresh stereo
frames/s, but that first deferred-readback candidate handled only HDR targets.
Subsequent instrumentation confirmed ordinary gameplay captures format 22
(X8R8G8B8), so the repeat is **not evidence that deferral improved performance**.
The candidate now stages this format too, with an explicit activation log.
It remains opt-in via BLVR_DEFER_STEREO_READBACK. Both eyes retain one matching
source frame/pose/display-time identity, and failed pairs remain unpublished.
All 19 files were restored after that run.

`meta-cinematic-body` still fails body acceptance: the neck closure is dark,
and the Separator tutorial has partially missing arms/body surfaces. Expanding
the cinematic camera collection bounds did not resolve that defect. Look-down
captures expose surface/depth disagreement. Static verification identified
DynamicMeshSnapshot's separate colour (RVA 333e80), depth (333f30) and auxiliary
(333f70) render virtuals. The private geometry override previously scoped only
the first. The candidate now scopes the same exact edited player snapshot in
all three paths, with independently verified prologues and correct 3/3/2-argument
thiscall signatures. Hook installation rolls back if any site fails. This is
still awaiting final-eye verification in `meta-depth-body`. All 19 prior files
were restored. Profiling now splits eye tone mapping from CPU pixel copying.


### Confirmed cinematic near-plane fix

The live paused Separator camera still had projection depth terms -1.00012207
and -0.500061, giving a 0.500 m near plane. Changing the gameplay camera alone
cannot correct a retained cinematic snapshot. The rendered OpenXR eye projection
now applies the same 0.020 m near plane and preserves the native far distance;
its existing derived matrices/inverses are rebuilt consistently. Unit checks
cover a palm at 0.3 m, near/far depth endpoints, asymmetric FOV preservation,
infinite far distance and atomic invalid-input rejection.

`meta-tutorial-near/tutorial-near-left-0.png`, right and down show both arms
present through the native Separator card. These are sequential final-eye stills,
not continuous-motion certification. The native pause remains active; the card
is attached to the left hand. All 19 save/config files were restored.

The collar still has an unnaturally dark closure. Applying the private mesh to
all native draw passes is retained for matching depth and colour geometry, but
this alone did not fix tutorial clipping or collar appearance. The observed
vertex declaration identifies +32 as FLOAT16_4 TANGENT, +40/+44 as COLOR0/1.
Cap tangent xyz is now orthogonal to its upward normal; the authored fourth
channel and vertex colours remain intact. Visual body acceptance remains open.

The actual deferred BGRA readback experiment (`meta-depth-body`) reduced fresh
standing delivery to 78.11 frames/s (89.43 game / 89.97 host); it was removed.
There is no remaining BLVR_DEFER_STEREO_READBACK production code. The following
normal-readback run measured 88.86 game / 82.39 fresh frames/s at 90.00 host.
These variable results do not establish sustained 90 Hz; thread scheduling and
copy cost remain under investigation. No resolution or effects were reduced.

The next native effects probe observes the verified 8-stack-argument stdcall
particle append at RVA 329440 (ret 20h), including exact system generation,
old/new count and 64-byte birth storage. It does not rewrite lifetime particles.


### Tracked native ribbon births

The opt-in BLVR_TRACKED_EFFECT_BIRTH path now transforms only newly appended
64-byte ribbon records at verified native RVA 329440. It preserves earlier
particles and native age/width/colour/lifetime bytes. Exact weapon ownership,
full pool generation, observed flags 201A0/201E0, setter equation, bounded birth
range, finite affine transforms and a published weapon pose no older than 50 ms
are required. The pose is the last successfully published source at birth,
not a new pose applied repeatedly to lifetime particles. This is still an
experimental path pending motion acceptance; it is not enabled by default.

In meta-tracked-birth the guarded path executed, including multi-particle
ranges. Twelve native axe actions reduced the Nun boss from 300 to 100 health;
twelve guitar actions reduced it to zero, with no native invulnerability.
Sequential left/right stills were captured. They do not prove continuous trail
attachment or physical haptics. All 19 save/config files were restored.
The effect-origin test also checks atomic rejection of malformed births and
byte preservation outside position/velocity/direction. The rig fixture passed
while the game was stopped.


### Continued body and performance investigation

In meta-driving-scheduling, three stationary native Deuce windows measured
76.27/74.34, 77.85/74.36 and 79.27/76.12 game/fresh frames per second for
original scheduling, performance-core selection and restored scheduling.
Both thread CPU-set selections were restored exactly. This does not establish
a scheduling benefit; no affinity change was added to production.

A streaming-load CPU copy was byte-exact for four full 9,437,184-byte images,
but the live staging allocation was ordinary PAGE_READWRITE, not write-combined.
meta-stream-readback regressed to 71.82 game / 70.35 fresh frames per second,
with 2.692 ms mean copying. The candidate header, code and environment option
were removed. Both runs restored all 19 save/config files.

Bounded owned-mesh shader captures identify native COLOR0 alpha as a packed
tangent-handedness/baked-occlusion value. The new cap previously copied the
under-chin occlusion onto a newly generated surface. Cap vertices now preserve
the handedness sign with full occlusion visibility. Five geometry tests pass.
meta-collar-material shows a lighter closure, but its broad flat appearance
still fails artifact-free body acceptance. All 19 files were restored.

The next opt-in BLVR_REUSE_WORLD_TAIL candidate skips the repeated native
lighting/effects/composite block only after successful stereo publication for
that exact renderer, scene and source. The complete 62-byte block at RVA
2d667b is fingerprinted before hooking; execution rejoins at 2d66b9, preserving
remaining postprocessing, UI and cleanup. The one-use completion is invalidated
by failed/new transactions, other scenes and other renderers. Guard tests pass;
meta-world-tail is the pending live car/pause/performance run.


The meta-world-tail pause test kept native frontend state 2 throughout four
head/hand poses and a two-second held locomotion input. Player root and vehicle
position were bit-identical in all five samples. Sequential final-eye images
show the left-arm menu following the raised/moved hand and remaining available
as the head turns. This confirms simulator pause tracking and frozen locomotion
for this car state, not full temporal/menu-selection acceptance.


### Per-frame driving budget and identity

The first guarded world-tail run (meta-world-tail) completed 180 valid driving
samples, but travelled only 18.63 m around the starting area after the pause
exercise. It measured 86.10 game / 79.62 fresh frames per second across 40.27 s.
The pause test also permits head translation while the native world stays paused.
All 19 save/config files were restored.

The repeat meta-frame-lineage run travelled 331.90 m with 180 valid samples.
It measured 81.06 game / 86.98 host / 72.83 fresh frames per second over 40.42 s.
Game mean/p95/p99/worst were 12.337/17.963/30.598/87.714 ms. A hitch cluster around
11–13 seconds affects both game and host. This cannot be assigned to simulation,
asset streaming, GPU saturation or another process from these scopes alone.
There is no sustained 90 Hz pass and no matched-route claim of a tail-skip gain.
The render-tail and tracked-ribbon changes remain opt-in pending wider review.

Mean game costs: eye render call wall spans 3.130 ms, readback/lock 3.801 ms,
CPU eye copying 2.641 ms, native UI capture 0.534 ms, residual 2.230 ms.
The residual contains pacing and uninstrumented native/scheduling time.
Native UI capture reaches 48.315 ms in one 79.789 ms frame; another 87.714 ms
frame has 70.093 ms outside these named stages. These are measured scope
locations, not proof of the underlying stall cause. GPU eye timestamp spans
average 3.762 ms and overlap CPU/readback timing; do not add them to the budget.

Profiler CSVs now explicitly record source_frame, transport_transaction and
producer_epoch in both processes. The old game transaction column is a source
counter and the old host transaction column is a transport counter. Legacy
columns cannot be directly joined. The new run has 3,515 exact host-to-game
identity matches with zero source mismatches in the driving window. End-of-frame
QPC stamps are not publication or input-to-photon timestamps.

scripts/frame_budget_report.py exports every frame, nested-scope-safe attribution,
GPU span joins, screenshot-overlap flags, percentile/worst-frame tables and PNG/SVG
plots. Reports are in each run's frame-analysis folder. The x86 build, x64 build,
host self-test and three existing analyzer tests pass. The new fields were also
verified live. All 19 save/config files were restored after the final run.

## Direct GPU transport proof

Normal world stereo now shares GPU textures between the 32-bit DXVK producer
and the 64-bit native D3D11 host. Public DXVK interop exposes the Vulkan device
and source images. Three pairs of shared D3D11 textures are imported into Vulkan;
a ready fence publishes a complete pair and a release fence protects reuse.
The producer never queues a host-consumption wait on the game's GPU queue.
Unsupported backends and title/loading frames retain the CPU path.
`BLVR_GPU_EYES=0` explicitly disables the new default GPU path.

The independent native D3D11 consumer test validates every RGB pixel in changing
left/right patterns at 64, 1536 and 128 pixels square, plus partial-pair rejection,
stopped-consumer ring exhaustion, resource generations and shutdown. DXVK's
public texture transition is required before flushing: raw Vulkan barriers alone
do not drain deferred DXVK clears. Source images are queried again after flushing.
The rebuilt x86 producer and x64 host pass transport and protocol tests; the
geometry and frame analyzer suites pass six and three tests. Physical-feedback
checks pass 295 cases, and the owned first-person rig test passes.

`outputs/physical-feedback/meta-gpu-driving/frame-analysis/report.md` contains
3,631 individually attributed game frames with pacing separated from native work.
Eye readback and CPU pixel conversion are zero in this window. GPU transfer
submission costs 0.485 ms on average; this measures CPU submission time, not GPU
execution. Exact producer/transaction joins match 3,631 host submissions with
zero source mismatches. GPU render spans overlap CPU timings and are not additive.

The proof also enables `BLVR_REUSE_WORLD_TAIL`, `BLVR_XR_RENDER_WAIT` and
`BLVR_HOST_FRAME_PACING`; these remain experimental options. Do not attribute the
measured result to the default launcher configuration alone. The earlier CPU-path
driving run measured 81.06 native FPS and 72.83 fresh images/s, but traveled a
different distance with the same fixture and script; this is not an exactly
matched route comparison. The bounded GPU run's worst frame was 18.914 ms.

Twelve pause head/hand poses preserved identical native player/car position
despite held throttle. The subsequent `meta-gpu-onfoot` run reached Separator and
Clementine pickup cinematics, selected native axe 1 and guitar 2 through their
matching shoulders, and recorded native damage during the Druid wave. These are
interaction smoke checks, not full weapon-contact, effects or audio acceptance.
The rounded neck closure remains visibly unnatural in shading; its visual gate
is still failed. Both sessions stopped and restored all nineteen backed-up
save/configuration files. No physical vibration or comfort claim is made.


## Asynchronous UI readback and cervical articulation follow-up

Native UI readback now uses three system-memory surfaces with completion queries.
It publishes only a completed, nonblocking lock and retains that snapshot's own
source frame, tick and UI flags. Pause and Stats menus were exercised through
native controller input. In `meta-async-ui-driving`, mean UI capture fell to
0.076 ms (p95 0.239 ms); that bounded 40.31 s drive delivered 90 fresh images/s,
zero repeats in 3,628 host frames, and zero source-identity mismatches. Maximum
game-frame interval was still 16.355 ms. This is not a worst-frame 11.11 ms pass.
GPU submission now exposes nested flush, submission-queue lock and submit timings.
The frame report separates pacing from other wall time and does not invent
capture-excluded statistics for windows without capture interval records.

`meta-smooth-combat` exercised native Separator/Clementine pickup prompts, both
shoulder draws, native damage, the original sayings wheel, and six physical
string-crossing events without attack-button injection. A 30.09 s on-foot window
and the valid 13.50 s guitar-combat prefix before player death had no repeated
host frames. The endpoint audio capture was non-silent and the native process
was unmuted, but it was not an isolated sound-identity or listening test. The
campaign-locked solo wheel was not proved by that early checkpoint.

The original collar closure looked like a dark stump because the complete neck
subtree was collapsed and its replacement was weighted rigidly to SpineTop.
Geometry fixes alone did not solve that. A private green-cap diagnostic confirmed
which surface was visible; no green diagnostic cache is used by normal launch.
The new head/neck solve anchors the authored eye offset to the exact joined HMD
pose, preserves both cervical segment lengths, splits rotation between neck and
head, and transfers rotation beyond a 65-degree avatar cervical bend to the upper
torso. This is an avatar bend policy, not a physical chin/chest collision claim.
The headset camera is not clamped. Spine correction propagates through native side
branches; arms are resolved toward their prior controller or wheel wrist targets.
Pelvis/seat ownership and the native simulation remain unchanged.

Native face, hair and beard palettes remain collapsed. Only exact owned closed
geometry gets a temporary solved Neck1 palette, scoped to the three inspected
retail colour/depth shader variants and restored after each draw. Closed boundary
vertices share the retained wall's weights. Tracking-join failure falls back to a
closed collar from the current snapshot. BLVCAP03 binds the cache to its skeleton
signature. Setup now generates/validates it, normal launch selects it, and release
audit forbids shipping `.capcache` retail data. The rebuilt local setup executable
passes `--check-assets` against the real private cache (212 bones, 27 subsets,
8 textures). Both x86 and x64 builds pass.

Validation: 8,442 synthetic standing/seated neck poses preserve eye anchor and
segment lengths and obey the measured avatar rotation limit; native snapshot
ownership/fallback/restoration tests pass; nine geometry tests pass, including
concave closure winding and articulated seam weights; six asset-validator tests
and seven setup tests pass; physical feedback logic passes 295 cases. Final-eye
stills from `meta-neck-ik` and `meta-neck-ik-standing` show a closed chest/neck
presentation at steep downward gaze in both eyes. Seated yaw/roll/lean and looking
up were also sampled. These are sparse paired captures, not a continuous-motion
or physical-headset certification. Early `standing-neck-*` captures were taken
while a cinematic was paused and are rejected as body evidence; the later
`actual-standing-neck-*` captures require stable native first-person gameplay.

The new standing window delivered 90.007 fresh images/s, zero repeats in 2,745
host frames (30.50 s), with game p95 11.875 ms / p99 12.862 ms / maximum 16.645 ms.
The on-foot recheck recorded nine axe actions with four damaging samples and six
guitar actions with four damaging samples, using retail targets and health rules.

The first neck driving run delivered 89.950 fresh images/s with 2 repeats in
3,624 frames. Slow DXVK flush/eye-render spans coincide with those misses; rig
work was 0.08–0.13 ms around them. The later final-binary drive near the temple
gate traveled only 31.15 m and delivered 87.954 fresh images/s, 79 repeats in
3,647 frames, and a 26.281 ms worst game frame. It is a failure of the requested
90 Hz consistency gate and is not route-equivalent to the earlier 283–285 m
runs. All completed sessions restored their nineteen save/config files.

The user reports road pieces beneath the large door popping in/out with distance
in both eyes and the flat view. This shared world-visibility/depth issue is open.
Diagnostic near/LOD controls and depth-format logging are being used to distinguish
collection/LOD from depth precision; no cause or fix is yet claimed. Whole-game,
continuous motion, campaign-wide wheel availability, physical haptics and comfort
remain unproven.


### Doorway ground visibility investigation

The user identified the ground immediately below the large temple doorway, viewed from farther back and off to the side. The supplied screenshot matches `meta-road-rays/mapped-corner-left-0.png`; retain it as a failing visual reference, not a pass. The dark strip is present in both submitted eyes and the desktop diagnostic. Its cause remains unresolved.

Added an opt-in native line-query adapter (`BLVR_DIAGNOSTIC_RAYS`) and a session-checked Python client. The retail script CastRay registration and x86 calling convention were inspected before use. Private evidence records the exact EXE hash, original function anchors, query layout and retained-handle release. Live positive controls hit courtyard terrain and doorway structure; an upward negative control misses. The doorway floor scan finds continuous collision near Y=74.98 under the visually missing strip. That establishes collision support, not visible geometry correctness.

A bounded floor/edge scan made 3,973 line queries and produced a candidate route. It is not a swept vehicle query. Native driving rejected tight bends that these line samples could not certify; the harness stops on lack of progress and retains the failures. No player transforms, mission state, or collision flags were changed. The route is being refined using actual heading, turning response and measured hit normals.

The first near-plane-only experiment used 0.02, 0.05, 0.1 and 0.5 at a stationary car. It did not demonstrate removal of the reported strip. A 0.5 near plane clips nearby car/body geometry and is not a product fix. Normal near distance remains 0.02. `meta-road-near05`, `meta-road-rays` and `meta-road-depth-ab` stopped and restored the 19 owned save/config files. The new opt-in visibility probe permits settled, fixed-view comparisons of near distance, native detail/LOD factors, frustum width and world-tail reuse; these diagnostic settings are not release defaults.

Corrected the depth-surface log label: the binding observed before eye setup can be a shadow atlas and is not proof of the actual world depth format. The finite-input neck patch was rebuilt and the 8,442-pose IK suite plus native rig restoration suite pass. No additional whole-game 90 Hz or physical-headset acceptance claim is made by this investigation.


### Doorway transparency correction (later evidence)

The stationary legacy/fixed/legacy comparison in `meta-road-origin-ab` isolates a render-camera ownership error. The legacy collection snapshot could face almost opposite the submitted VR view during reversing. At the user-confirmed corner, native collection position was approximately (-2325.913, 80.921, 2633.828), with forward (-0.9505, -0.1877, 0.2476); the submitted head view looked (0.9498, -0.0600, -0.3070). Replacing only the collection frustum left the other origin, basis and matrix carriers inconsistent with it.

`ApplyHeadsetCollectionOrigin` now constructs coherent full-world and camera-relative matrices in the existing main render-snapshot hook before geometry collection. It does not write the simulation/chase camera. Retail camera-proximity fading is disabled on this VR collection snapshot, because moving collection to the eyes otherwise fades Eddie and the car. Authored/scripted mesh opacity remains native. Changing only near fading, terrain texture rebasing, near distance, detail/LOD factors, frustum width or world-tail reuse did not remove the transparent ground in the failing view.

Both-eye captures `origin-0-*` show the under-door gap; `origin-34-*` restore the ground at the same car position. `origin-confirm-*` repeats corrected/legacy/corrected without moving the car. Mode 32 without suppression of third-person camera-proximity fade restored the ground but hid the car; that diagnostic combination is rejected. Production uses the coherent collection camera plus suppression of that camera-only fade. No diagnostic environment is required. The optional visibility file can deliberately reproduce legacy collection for comparisons.

Final hook SHA256: `524e77a87b5dcab509f551de0d2ee84395336ee9f9db83ce13c6b81f70e590c2`. `meta-road-fixed` uses that binary without the diagnostic visibility environment. The 14.34-second native car approach/pullback has six paired compositor samples plus stationary pullback images; all twelve motion images were reviewed. The doorway ground remains present in those samples. The approach triggered the retail door opening and enemies, and a subsequent native death returned to the checkpoint; these are retained in the evidence rather than presented as an unchanged scene. The corrected closed-door ground was also inspected in the flat game window using the computer-use capture path. This is sparse temporal coverage, not a continuous 90 Hz recording or whole-game artifact-free certification.

`blvr_tracked_basis_test` passes full-world versus relative projection equivalence at large map coordinates, rotated heads, near/far points, invalid-pose atomic rejection, and a retained-chase-origin negative fixture. The x86 hook builds and diff whitespace checks pass.

The same captured motion window does NOT pass the performance target: game 88.917 FPS, host 90.010 Hz, 85.687 fresh game images/s, 62 repeated submissions out of 1,291, game p95 15.246 ms / p99 18.728 ms / maximum 23.527 ms. Excluding explicitly recorded capture-call intervals still gives game p95 15.448 ms. Mean eye-render calls cost 5.120 ms, GPU transfer submission 1.207 ms, native UI 0.117 ms and other unattributed native wall time 2.780 ms; GPU pair spans average 5.709 ms and are not additive with CPU-side timings. Frame-level CSVs and plots are in `meta-road-fixed/frame-analysis`. Broader 90 Hz work remains open.

The final `meta-road-fixed` runner stopped cleanly and restored all 19 owned save/config files. The installed game hook hash matches the tested final build.
