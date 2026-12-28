# runtime

The live engine behind `aulos.h`. Game threads: `playback.cpp` (start, stop),
`plan.cpp` (which voices an event becomes), `slots.cpp` (the voice pool),
`voice_control.cpp`, `monitor.cpp`. Audio thread: `commands.cpp`,
`voice_render.cpp`, `placement.cpp`, `states.cpp`, buses and limiter.
The audio thread never allocates or locks: game threads talk to it through the
rings in `rings.h`.
Tests: `tests/test_events.cpp`, `test_aulos.cpp`, `test_health.cpp`,
`test_fx.cpp`; cost: `tests/bench_aulos.cpp`.
