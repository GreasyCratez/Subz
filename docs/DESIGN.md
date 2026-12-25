# Subz: design notes

## What it is modelled on

The **working principle and the look** of the subharmonic synthesizer boxes of the late 1970s and of their later two-band rack form.
The method is in a long expired patent: split the lows into bands, find the zero crossings, divide by two, let the loudness of the band
carry the new note. No circuit was measured, no recording compared, no code or artwork taken; no maker's name is on the plugin.

| From the sources | Here |
|---|---|
| Sub bands 24-36 and 36-56 Hz from inputs 48-72 and 72-112 Hz (manual, magazine review) | the same; 4th order split at 72 Hz |
| Output exactly one octave below | 0.00 cents off, 50 to 110 Hz |
| A level per band, a master, Low Boost after the sum, 3 lamps a band, bypass | the same |
| Listens to the mono sum; the sub is mono | the same |
| Kicks and low toms gain, snare and cymbals untouched (magazine review, 1989) | hats, snare, voice at 165 Hz: not one sample changed |

**Different on purpose.** On the hardware the divided square flips the polarity of the band's audio, and a low-pass removes the 3/2 tone that
this makes. That low-pass costs about 12 ms at 25 Hz. Here the divided wave steers a sine: same note, same envelope, nothing to filter. Drive
puts harmonics back by choice.

**Our reading, published nowhere:** the centre of Low Boost (65 Hz), the largest sub level (+6 dB), the lamp marks (-32 / -22 / -12 dBFS).
**Ours altogether:** Tail, Drive, Mode Note and Tune, Phase Auto, Tight, Mono Lows, Threshold, Mix, the amber screen, BENT.

## Sound

Signal flow at the top of `src/sub_engine.h`. What was hard:

- **One bass, one sub.** The lead listener plays; the two bands take over only for two different notes, or for one bass with a very loud 2nd or 3rd
  harmonic. A relation of 2 or 3 within 1.5 % counts as a harmonic, not as a note.
- **Phase Auto must measure what is heard.** The first version compared the dry lows through a low-pass with the sub before its 17 Hz high-pass.
  The two filters turned the phases apart, so the sign it chose for a 42 Hz kick was the wrong one. Now both go through the same filters.
- **No corners.** A new pitch at a crossing was a step in the speed of the sine: a tick 34 dB under the kick. It now bends over in 3 ms.
- **The ceiling touches only what was added**, and never pushes below the input's own peak.

| Measured (`tests/dsp_test.cpp`) | |
|---|---|
| Anything else in the sub (source, 3/2, 2, 5/2) on a tone | under -95 dB |
| 16 bass notes with strong harmonics, octave below against all else | 16 dB at worst |
| Kick: sub starts / at half height | 11.7 ms / 18.3 ms |
| Clicks over 250 Hz, against the sub: kick / 808 / fast kicks, long tail | -41 / -45 / -44 dB |
| Phase Auto on 50 kicks and settings against the better fixed sign | never more than 0.04 dB behind; the wrong sign costs up to 2.7 dB |
| Tail against the dial, 300 ms to 3 s | within 2 % |
| Mode Note, 23 notes | within 0.05 cents |
| Low Boost +9 | 9.0 dB at 65 Hz, 0.2 dB at 1 kHz |

**Where it fails:** two low notes closer than about a fifth (55 + 65 Hz) give neither octave. When a harmonic is more than about 1.5 times as loud as
the note itself, the harmonic can win and the sub lands on the wrong note. The harmonic tests stop at that limit.

**Seen to fail when broken:** Phase Auto reversed, the bends left on with BEND down, the phase correction off, the crossing hysteresis removed.

## Screen

`tools/panel_geom.py` (positions) > `tools/panel_paint.py` (print + parts list) > `tools/dyn_plates.py` (Blender Cycles) > `tools/make_skin.py`
(TUI, Q-Links, previews). `src/gc_dyn.h`, `dyn_plates.py` and `dyn_skin.py` began as Limitz's; the spun hi-fi knob, the round lamp and the rail,
aluminium and amber materials were added here. `make_skin.py` stops if the baked plate is older than the scene.

- One page, two rack units, four Q-Link columns of real controls running through both units. The amber screen belongs to no column.
- Tune's window says FOLLOW while Subz follows; the parameter stays live and the window shows the note again in Mode Note.
- The picture is written like a radar screen: one column at a time, two dark ones ahead, 38 columns for about 3 s. About 55 announcements a second
  while playing, none in silence.
- 17.8 MB unpacked. BENT: walnut mask, anglerfish, `REV GC-133`: loose divider clock, leaking filter, dead supply cap, mains pull, blown cone, light
  sensor, divide by three. The Chip keys are 50 px high here (40 on the shared board; done in `bent_spec.py`, `bent_board.py` is untouched).
