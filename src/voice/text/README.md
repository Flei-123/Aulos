# text

Written German and English to SAMPA sounds (entry: `analyse.cpp`): numbers and
abbreviations (`normalize.cpp`, `numbers.cpp`), German by rules
(`german.cpp`) with exceptions (`german_words.cpp`), English from the cut down
CMUdict (`cmudict_data.inc`, rebuilt by `tools/gen_cmudict.py`) with rough
rules for unknown words (`english.cpp`).
Tests: `tests/test_voice.cpp`.
