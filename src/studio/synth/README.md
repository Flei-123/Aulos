# synth

`patch.h` is the format (layers: oscillators, noise, FM, resonators, samples),
`parse.cpp` reads it, `render.cpp` plays it, `presets.cpp` holds the built in
instruments and drums. Music and sound effects both render through here.
Tests: `tests/test_studio_music.cpp`, `test_studio_sfx.cpp`.
