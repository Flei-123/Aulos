# bank

Turns a JSON bank into buses and events (`bank_loader.cpp`, entry:
`aul_load_bank*`). Runs on the game thread while the audio thread is parked.
Tests: `tests/test_aulos.cpp`.
