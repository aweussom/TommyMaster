# TommyMaster

**[Download TommyMaster for Windows (TommyMaster-Setup.exe)](https://github.com/aweussom/TommyMaster/releases/latest/download/TommyMaster-Setup.exe)**,
or [all the Tommy instruments at once](https://github.com/aweussom/TommyCommon/releases/latest/download/TommyInstruments-Setup.exe) (a small installer that lets you tick the ones you want and fetches them).
Windows 10 or 11, 64-bit; it installs the VST3 plug-in where every host looks for it. Windows may say the installer is from an
unknown publisher (it is not code-signed): click *More info*, then *Run anyway*. Uninstall it under *Settings > Apps*.

The master section for a whole mix, as one VST3 effect for Windows 11: it brings every song to the same loudness, gives it body and air,
and lets nothing out above the ceiling. GPL-3.0-or-later.

| | |
|---|---|
| Auto level | Off to begin with, in every preset too: the user or the host switches it on. Brings the mix to a target loudness, from the input's loudness over the last 30 s (so verses and choruses keep their difference): -11 LUFS to begin with (-9 is as loud as most records; streaming services play at -14). Holds still in pauses. Off, it goes back to 0 dB (at once in silence or when play starts); switched on, it learns afresh: a host that knows its song can keep it off through a quiet intro and switch it on as the band comes in. Stops pushing when the chain already takes 6 dB off: past that, louder in is only flatter. |
| Input | The level in, before everything; the auto level adds to it. |
| Parametric EQ | A low cut and four bands over 20 Hz to 20 kHz: bands 1 and 4 a shelf or a bell, 2 and 3 bells, each with frequency, gain and Q; a curve shows what they do together. TommyFX's PEQ, with the same control names, plus the low cut. Off to begin with. |
| Glue | Airwindows ButterComp2: a gentle compressor that holds the mix together. |
| Tape | Airwindows ToTape9: tape saturation, body and a firmer low end. |
| Air | Airwindows Air4: brightness up top. |
| Louder | Airwindows NC-17: louder by saturating, 3 dB to begin with. |
| Limiter | Last: no peak above the ceiling (-1 dBTP), between the samples either (true peak, four times the rate). 3 ms look-ahead; it lets go quickly after a short peak and slowly when it has been holding a loud passage. |

Presets (the menu top right, and the host's programs; `docs/TommyMaster-presets.tsv`): **Loud (-9)**, **Moderate (-11)** as it starts,
**Streaming (-14)** (no NC-17: services turn it down to -14 anyway), **Limiter Only** (only the limiter, the sound untouched) and
**Gentle** (-12, less glue and tape, no NC-17). A preset sets every control, the auto level too: off (a target only counts once it is switched on).

The panel shows the loudness (short-term, momentary, integrated since playing started), the true peak, what the auto level gives and what
the limiter takes. A host that draws its own panel can read the same as read-only parameters: `limit_reduction`, `level_gain`,
`meter_momentary`, `meter_short`, `meter_integrated`, `meter_true_peak` (`docs/TommyMaster-parameters.tsv`, column 8 says `meter`).

The sound comes out about 3 ms late (150 samples at 48 kHz), always, and the host is told so.

## Building

The folder belongs in `instruments/effects/`, beside `instruments/common`. From `instruments/`:

```
pwsh -File common\build.ps1 effects\TommyMaster -Test
```

- `build\Tests.exe "[.params]"` writes the parameter table again after a change.
- `build\Tests.exe "[.file]"` with `MASTER_IN`, `MASTER_OUT` (and `MASTER_SET="id=value ..."`, `MASTER_SETTLE=1`) puts a WAV through it.
- `build\Tests.exe "[.snapshot]"` with `TOMMY_OUT` draws the panel; `"[.cpu]"` measures the load (about 3 % of one core, all on).
