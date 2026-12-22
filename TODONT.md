# Tried and not kept

## Auto level held back by the limiter's peak meter (2026-12-19)

The first rule stopped raising the level when the limiter's meter (up at once, down 20 dB a second) passed 10 dB. On the acoustic song with
only the limiter on it went to +23 dB and the limiter took 12 dB or more. The chain's own saturation (tape, NC-17) flattens before the limiter
does, so no limiter reading sees it. **Verdict:** measure the whole chain instead: loudness in plus the gain, against loudness out, over 3 s;
more than 6 dB taken off, it stops raising and backs off. Then the acoustic song stays at -10.2 LUFS instead of -9.

## A test tone started afresh at each call (2026-12-19)

The click test restarted its sine at phase 0 each time the harness ran a stretch; every section seemed to click at the 150th sample (the
latency). **Verdict:** the harness, not the plug-in: one tone across the calls.

## Auto level as a loop on the output's 3 s loudness (2026-12-19)

The first auto level moved the gain toward the target from the OUTPUT's short-term loudness (3 s), 4 % of the error per 100 ms. The user
switched everything off but the auto level and heard the volume pump. Measured on a band at -14 dB: the gain swung 5.6 dB between 8 s verse
and chorus, 6.3 dB with 2 s phrases 10 dB apart: it rode the song's own dynamics, as a hand on the fader would. The limiter and saturation
had hidden it. **Verdict:** feed-forward from the INPUT's loudness over 30 s, gated as R128's integrated, minus what the chain does (averaged
over 10 s); 1 dB/s up, 2 down, faster only in the first 3 s. The same cases: 0.0 and 0.4 dB. A test holds it under 1.5 dB.

## The parametric EQ beside the meters, or beside the old EQ (2026-12-22)
**Verdict: no; the PEQ replaced the three-band EQ.** **Why not:** beside the meters the window was 938 px wide; KompEaze shows it in a
panel next to 8-10 channel strips that need over 700 px, and even 614 is tight. Tabs ("EQ | PEQ") in the old EQ's box fit (614 x 640)
but kept two EQs that do the same; the user: the old one is not needed, and old songs' settings do not matter ("Spike" mode). The PEQ
got the old EQ's one extra, the low cut.

