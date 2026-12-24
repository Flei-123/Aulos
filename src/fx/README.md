# fx

Bus effects behind one interface (`effect.h`): EQ, compressor with sidechain,
delay, saturation, algorithmic reverb and convolution. `registry.cpp` creates an
effect from its JSON description; a new effect is added there, nowhere else.
The studio uses the same effects for offline mixing.
Tests: `tests/test_fx.cpp`.
