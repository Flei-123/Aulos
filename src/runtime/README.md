# runtime

The live engine behind `aulos.h`: device, commands from the game thread, voices,
buses with sends and sidechain, limiter. The audio thread never allocates or
locks: the game thread talks to it through the rings in `rings.h`.
Tests: `tests/test_aulos.cpp`, `test_health.cpp`, `test_fx.cpp`;
cost: `tests/bench_aulos.cpp`.
