# voice

Speech and song at run time, behind `include/aulos_voice.h` (entry: `speak.cpp`).

text (`text/`) -> sounds (`phones.cpp`) -> timed utterance (`prosody.cpp`
spoken, `sing.cpp` sung) -> one control frame per 5 ms (`track.cpp`,
`frame.h`) -> a sound generator (`formant.cpp` after Klatt, `tube.cpp` after
Kelly and Lochbaum) -> `effects.cpp`. A new generator implements `generator.h`.

Deterministic on purpose: own sin/exp (`det_math.h`), fixed noise seeds, no
fused multiply-add (build.sh, CMakeLists.txt). Nothing here is taken from
eSpeak, Klatt's program, SAM or DECtalk.

Tests: `tests/test_voice.cpp` (golden checksums). A request on the command
line: `build/voice_say request.json out.wav`.
