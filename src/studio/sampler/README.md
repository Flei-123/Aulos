# sampler

`sfz.cpp` parses, `play.cpp` picks a region and resamples it (Hermite),
`library.cpp` turns downloaded recordings into measured SFZ instruments
(`music.library`). Recordings are fetched by `tools/fetch_library.py`.
Tests: `tests/test_studio_music.cpp`.
