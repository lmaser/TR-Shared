# GRA-TR grain ribbon acceptance

## Scope

This contract covers only the 408 x 72 logical-pixel signature band. It does not
change the shell, macro deck, task pages, DSP result or parameter ownership.

## Required states

1. Inactive: one centred baseline, no other marks.
2. Triggered capture: one envelope, one source span and one bounded read cursor.
3. AUTO/OLA: one master envelope with the actual representative active count,
   rendered as no more than three read heads.
4. Reverse: cursor progress comes from DSP telemetry and travels in the effective direction.
5. Back-and-forth: one envelope with a folded internal path; no pair of boxes.
6. Short and long extremes: envelope remains inside 3%..97% horizontal bounds.

## Geometry assertions

- `baseline == 0.5` for every state and visual style.
- The master envelope, source span and every read head stay in normalized range 0..1.
- Every read head remains between the master-envelope start and end.
- Increasing lifetime increases envelope width.
- Changing source span changes only source endpoints.
- Changing taper changes only envelope curvature.
- Changing pitch changes only read-head inclination and phase rate; it does not
  change master-envelope width.
- Voice count quantizes to zero through three and never invents particles.

## Motion assertions

- Parameter changes may interpolate geometry, but do not advance read phase.
- Only processor-published phase telemetry advances cursors.
- Inactive, frozen and Reduced Motion states are stable under repeated refresh.
- Output peak may alter bounded opacity only; it cannot alter positions or voice count.
- GRA gates that bounded opacity response with a non-zero real voice count. Dry
  output alone cannot make the inactive baseline pulse.

## DSP telemetry contract

- The processor publishes one read-only snapshot after each completed audio block.
  It never writes telemetry atomics per sample.
- The representative lane is DSP channel 0. Stereo widening or dual-channel
  decorrelation must not duplicate the visual voice count.
- Normal capture publishes the active primary voice followed by its real
  crossfade tail. Continuous AUTO/OLA publishes its three actual OLA voices.
- `phaseA..C` are normalized effective source read positions. Reverse therefore
  descends through the source and BNF follows the folded forward/reverse read.
- `grainLifetime`, `sourceSpan`, `pitch` and `taper` form the responsive control
  frame. They come from the processor's effective smoothed runtime values after
  MIDI/SYNC priority, scan and pitch-span rules, and safety floors. They must not
  wait for a locked voice to wrap or relaunch.
- `phaseA..C`, `voiceCount` and `direction` form the voice frame and come only
  from real representative DSP voices.
- Inactive, unprepared and released processors publish zero voices and zeroed
  geometry values. Telemetry is neither preset state nor an automatable parameter.

## Phase boundary

The shared geometry, renderer and processor telemetry are connected in production.
The causal-motion policy interpolates only lifetime, source span, taper and small
direction-valid phase steps. Voice count, direction, wraps, relaunches and invalid
phase directions adopt the complete backend snapshot immediately. System reduced
motion adopts snapshots directly and disables meter response.
