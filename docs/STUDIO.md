# Aulos studio: commands and formats

`aul_studio_run(command, json)` (`include/aulos_studio.h`), or from a shell:

```
build/aulos_studio <command> '{"key":"value"}'     # or a .json file
```

Every reply is `{"ok":true,"data":{...}}` or `{"ok":false,"error":"..."}`.
Everything is offline, 48 kHz stereo, and repeatable: the same input and seed
write the same bytes.

## Commands

| command | parameters |
| --- | --- |
| `music.build` | `score` (file) or `text`; `out` (wav); `stems` (folder); `library`; `base`; `bank` with `set` |
| `music.instruments` | `library`: what can play, with articulations and drum names |
| `music.library` | `library`: measure downloaded recordings and write the instruments |
| `sound.build` | `name`; `template` or `recipe` or `recipe_file`; `bank` or `dir`; `seed`, `variations`, `size`, `tone`, `length`, `rpm`, `surface` |
| `sound.templates` | `template`: print its recipe for the same parameters |
| `sound.check` | `file`; `score` or `text`; `stems`; `picture` (png); `profile` |
| `help` | the list above |

`library` defaults to `$AULOS_LIBRARY`, else `~/.cache/aulos/vsco2`.

## Adaptive game music

A score with a `loop` line and one tempo becomes layers of a game bank:

```json
{"score": "chase.score", "out": "chase.wav", "bank": "assets/audio/bank.json",
 "set": {"name": "chase", "fade_beats": 2,
   "layers": [{"tracks": ["pad"], "from": 0}, {"tracks": ["drums", "bass"], "from": 0.4},
              {"tracks": ["brass"], "from": 0.75}],
   "stingers": [{"name": "hit", "file": "hit.wav", "quantize": "beat"}]}}
```

A layer is audible while the intensity lies in `from` .. `to` (0..1). The
runtime (`aul_music_*`) changes layers on bar lines only. Stinger files are
relative to the bank, `quantize` is `now`, `beat` or `bar`.

## Recorded instruments

```
python3 -I tools/fetch_library.py            # about 1.3 GB, VSCO 2 CE, CC0 1.0
build/aulos_studio music.library             # once: tunes and levels every file
```

Besides strings, brass, woodwinds, harp and percussion this includes `piccolo`,
`glockenspiel`, `piano` and `organ_pipes`. After adding recordings run
`music.library` again; the index is not refreshed on its own.

The cache lives outside every repository and is never shipped whole: a game
contains built tracks only. The VSCO 2 CE readme asks for credit
("Versilian Studios Chamber Orchestra 2: Community Edition").

Without a library only the synth instruments exist.

## Score format

One piece of information per line; `#` after a blank starts a comment.

```
title   Chase
tempo   140              # per section: section x 4 tempo=120
meter   4/4
key     Em               # information only
seed    7                # same seed, same performance
humanize 7 0.06          # timing in ms, strength 0..1
master  lufs=-16 reverb=2.6 predelay=25 ceiling=-1
masterfx [{"type":"eq","bands":[{"type":"highshelf","freq":8000,"gain":2}]}]
loop                     # the tail wraps to the start (game loops)
chords  Em C G D         # default for every section, one per bar, "Em,D" splits

inst strings = violins vol=-2 pan=-0.3 send=0.3 lowcut=150 width=1.2
inst low     = synth:sub_bass duck=drums:8        # pushed down by "drums"
inst mine    = patch:my_patch.json                # your own synth patch
inst drums   = kick fx=[{"type":"compressor","threshold":-20}]

section a 4 chords="Em C"
 dyn p<f                          # for every track of the section
 strings (mf<ff): e5:2 g5 | b5:4  # own dynamics for one track
 cellos @spic: arp "1 5 8 5" step=1/8
 violas: hold voices=3
 drums: kick "X...x..." snare "....X..." step=1/16

form a a b a                      # default: every section once, in file order
```

Dynamics: `ppp pp p mp mf f ff fff`, joined by `<` or `>`.

Track lines, told apart by their content:

| kind | form | meaning |
| --- | --- | --- |
| melody | `d4:2 [f4 a4]:4 r:1 \|` | note:beats, chord in brackets, `r` rest. A length stays until the next one. A shorter line repeats until the section is full. `\|` checks the bar length. |
| hold | `hold voices=3 [top\|root\|bass]` | the section's chords as long notes, voiced smoothly |
| arp | `arp "1 5 8 10" step=1/8` | chord degrees `1 3 5 7 8 10 12 15`, `x` whole chord, `.` rest, `-` longer |
| hits | `hits "X..x" step=1/4` | the whole chord in a rhythm |
| drums | `kick "X...x..." once` | `X` accent, `x` hit, `o` soft, `r` ruff, `.` silent, `-` longer. `once` plays it one time, `end` places it at the end of the section (for swells). |

Note suffixes: `>` accent, `'` short, `_` long, `~` tie, `!0.5` own strength.
Note names: `c4` is middle C, sharps `f#4`, flats `bb3`.
Chords: major, `m dim aug sus2 sus4 5 6 m6 7 m7 maj7 add9 madd9 m7b5 dim7`,
slash bass `C/E`.

## Synth patches and sound recipes

One format, one renderer. A recipe is a patch with a timeline:

```json
{"duration": 2.0, "tail": 1.0, "loop": false, "peak": -1, "bus": "sfx",
 "layers": [
   {"source": "sine", "freq": [[0, 90], [0.3, 40]], "attack": 0.002, "decay": 1.2,
    "sustain": 0, "drive": 8},
   {"source": "white", "at": 0.05, "filter": "lowpass", "cutoff": {"rel": [[0, 6000], [1, 300]]}}
 ],
 "fx": [{"type": "reverb", "decay": 2.5, "mix": 0.25}],
 "event": {"volume": 0.8}}
```

* `source`: `sine triangle saw square white pink brown fm resonator sample` (`file` for sample,
  `start` seconds into it; `freq` is then the playback rate, 1 = as recorded)
* values over time (`freq amp pan cutoff fm_index`): a number, `[[seconds, value], ...]`
  or `{"rel": [[0..1, value], ...]}` relative to the layer's length
* envelope `attack decay sustain release`; `at`, `length`, `gain` (dB)
* `filter` (`lowpass highpass bandpass`), `q`, `cutoff`, `keytrack`, `filter_env`, `filter_attack`, `filter_decay`, `lfo_rate`, `lfo_depth`
* `voices detune width semitones drive vibrato_rate vibrato_cents vibrato_delay gate_rate gate_duty fm_ratio`
* `resonator`: `modes: [[ratio, decay, gain]]`, `excite` seconds of noise

An unknown key is an error, never ignored. In a music patch (`inst x =
patch:file.json`) `freq` is a ratio to the note; in a recipe it is in Hz.

Effects (`fx`, `masterfx`, bank buses): `eq compressor delay saturation reverb
convolution`; a wrong parameter name lists the known ones.

`sound.build` writes `<name>.wav` (`_1`, `_2` ... with `variations`) and, with
`bank`, adds or replaces the event of that name. Templates: `impact whoosh riser
engine laser door thunder footstep` (`surface`: `stone wood gravel grass metal`).

## sound.check

Reports loudness (integrated LUFS, range, short-term curve), sample and true
peak, clipping, energy per band (sub, bass, low_mid, mid, high_mid, presence,
air), balance and stereo correlation, click times, inner gaps. With a score:
heard tempo, share of pitched energy on written notes, and with `stems` the
notes that are off pitch. `problems` lists findings in words. `picture` writes a
spectrogram with a loudness strip.

It cannot judge taste. A clean report means: nothing measurably broken.

## Reference balance

Profile `orchestral` (`src/studio/check/reference.cpp`) comes from public domain
orchestra recordings (Musopen collection, archive.org item
`MusopenCollectionAsFlac`, Public Domain Mark): 8 works, two 60 s excerpts each,
measured with this meter. The report gives the difference to their median; a
band is a finding only outside the second lowest .. second highest excerpt.
Measured on the same excerpts: -33 .. -15 LUFS integrated, far quieter than game
or trailer music, so loudness is judged against the score's target, not these.
There is no measured profile for trailer or electronic music: expect more sub
and air there. `"profile":"none"` turns the comparison off.
