# TommyMaster: credits and licences

TommyMaster as a whole is under the GNU General Public License, version 3 or later (`LICENSE`). The files keep their own notices.

- **Glue, tape, air, louder** (`engine/airwindows/`): [Airwindows](https://github.com/airwindows/airwindows) by Chris Johnson, MIT
  (`engine/airwindows/LICENSE`): ButterComp2 (commit `6d87013`, as in TommyFX: its two noise counters are `thread_local`), ToTape9, Air4 and
  NCSeventeen (commit `94cb6793`, unchanged).
- **Auto level, loudness meter, true peaks, limiter, equalizer, the shim and the plug-in**: ours. The K-weighting constants are ITU-R BS.1770's;
  the gating is EBU R128's. The filters are Robert Bristow-Johnson's (Audio EQ Cookbook). The limiter grew from TommyFX's.
- Look: [ToneWerk](https://github.com/Michi71/ToneWerk) by Michi71 (GPL-3.0-or-later). Framework: [JUCE](https://juce.com) (AGPLv3). Font:
  [Inter](https://github.com/rsms/inter) by Rasmus Andersson (SIL Open Font License 1.1).
