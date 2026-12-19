# Tried and not kept

## Auto level held back by the limiter's peak meter (2026-12-19)

The first rule stopped raising the level when the limiter's meter (up at once, down 20 dB a second) passed 10 dB. On the acoustic song with
only the limiter on it went to +23 dB and the limiter took 12 dB or more. The chain's own saturation (tape, NC-17) flattens before the limiter
does, so no limiter reading sees it. **Verdict:** measure the whole chain instead: loudness in plus the gain, against loudness out, over 3 s;
more than 6 dB taken off, it stops raising and backs off. Then the acoustic song stays at -10.2 LUFS instead of -9.

## A test tone started afresh at each call (2026-12-19)

The click test restarted its sine at phase 0 each time the harness ran a stretch; every section seemed to click at the 150th sample (the
latency). **Verdict:** the harness, not the plug-in: one tone across the calls.
