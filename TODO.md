# Open

- The user listens (the listening page, "NYEST: TommyMaster", 2026-12-19): is -9 too pressed, does tape and the rest beat "limiter only".
- Five factory presets (2026-12-19).
- Installed 2026-12-19 (bfa9045); jjazzlab told the ids and the latency. The ids freeze once the user saves a project with it.

- The auto level starts at 0 dB on a fresh load: the first seconds of the first song are quiet. Perhaps start from the first 400 ms.
- The limiter from TommyFX could move here (jjazzlab's note, 2026-12-19); TommyFX's own limiter stays, its ids are saved.
- Public on GitHub (aweussom/TommyMaster) with releases and a place in the meta-installer, 2026-12-19.
- Parked (2026-12-24): a lookahead for the auto level (it sees the band coming; seconds of latency, a new control at the end) and a
  ceiling on the boost while it learns. A quiet intro can still leave the band up to about 1 s too loud when the auto level stays on
  through it; a host that knows the song switches it off for the intro instead, which needs neither.
