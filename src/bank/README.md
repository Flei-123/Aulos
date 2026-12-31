# bank

Turns a JSON bank into buses, events and mix states. Entry: `aul_load_bank*` in
`bank_loader.cpp`; `samples_ahead.cpp` decodes the samples on every core first,
then one loader per part (`event_loader.cpp`, `event_links.cpp`,
`state_loader.cpp`). Unknown keys are errors (`keys.h`). Runs on the game thread
while the audio thread is parked.
Tests: `tests/test_events.cpp`, `tests/test_aulos.cpp`.
