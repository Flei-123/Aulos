# music

Adaptive music. A bank entry under `"music"` names looping layers of one piece
(built by `music.build` with `loop`), the intensity range in which each is
audible, and stingers. API: `aul_music_*` in `aulos.h`.

- `music_bank.cpp` reads the bank entry
- `music_player.cpp` audio thread: layers in lockstep, changes on bar lines
- `music_api.cpp` game thread calls and the change log (`aul_music_poll`)

Tests: `tests/test_music.cpp`.
