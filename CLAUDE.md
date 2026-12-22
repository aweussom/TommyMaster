# TommyMaster: rules

- Saved in projects, so never renamed or reordered: the parameter ids in `source/PluginProcessor.h`, new ones at the end. Nothing is saved
  by a user yet (2026-12-19): until the first install is used, ids may still change.
- The factory presets (`source/Presets.h`) are the host's program numbers and are picked by name: never renumbered or renamed, new ones
  at the end. Number 1, Moderate (-11), is the defaults: a new copy starts there (the user, 2026-12-19; until then number 0). `docs/TommyMaster-presets.tsv` is shipped and checked like the parameter table.
- A section is the id up to the first underscore, its switch `<section>_on` (JJazzLab folds by these, as for TommyFX); a gesture on a
  section's control switches it on.
- `docs/TommyMaster-parameters.tsv` is shipped in the bundle (`Contents/Resources`); a test checks it is the plug-in's own; write it again
  with `Tests.exe "[.params]"`. Column 8 says `meter` for a read-only meter: the plug-in sets it, a host only shows it.
- The meters (`ids::meters`) are not in `ids::all`: JUCE's meter categories (VST3 read-only), not automatable, stripped from the saved state.
- Airwindows (`engine/airwindows/`, MIT) stays unchanged, byte for byte (CREDITS.md has the one change, in ButterComp2, as in TommyFX).
  ToTape9, Air4 and NC-17 are TommyTube's copies (commit 94cb6793); their checksums are in TommyTube's `third_party/airwindows/README.md`.
- The limiter's ceiling holds between the samples (a test checks at eight times the rate). The latency is the same on or off.
- Loudness follows ITU-R BS.1770 / EBU R128 (a test: a 997 Hz sine at full scale on both sides is 0 LUFS).
- `source/Eq.h` is TommyFX's (TommyMaster uses its `Biquad`): change both.
- `source/ParamEq.h` is TommyFX's too, plus `responseDb` for the panel's curve: change both. The window stays 614 wide (at most about
  640 high): KompEaze shows it beside its channel strips (2026-12-22).
- Tests open no sound card: `common/build.ps1 effects/TommyMaster -Test`.
