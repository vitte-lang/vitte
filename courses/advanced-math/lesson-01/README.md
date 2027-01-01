# Vitte Advanced Math — Lesson 1

**Numerical methods and an orbital calculator.** This lesson is being built
against the checked-out compiler `2.1_01.2026`. Its capstone is a real Vitte
project that solves Kepler's equation for an elliptical orbit with both
bisection and Newton's method, checks the residual, and derives the orbital
radius. It also demonstrates the verified Math APIs for arithmetic, roots,
trigonometry, exponentials, logarithms, factorials, GCD, and LCM.

The production style is code-first and candid: terminal commands run at normal
playback speed, source appears progressively, and occasional mistakes are
shown through genuine compiler diagnostics before being corrected. The visual
presentation stays original to Vitte.

## Registry limitation

The official registry currently exposes Math `0.1.0` as compatible with
`1.0_12.2026`. The local compiler `2.1_01.2026` rejects that release, so the
lesson records the actual failed `vitte install math` command and uses the
repository's Math source through `VITTE_PACKAGE_PATH` for the working examples.
That path is explicitly a source checkout import, not an installed registry
dependency. The compiler-generated project manifest therefore has no Math
dependency or lockfile entry. Details and API contracts are in
[technical-audit.md](technical-audit.md).

## Reproduce the verified project

From the repository root:

```sh
./.bin/vitte --version
./.bin/vitte check courses/advanced-math/lesson-01/project/vitte-advanced-math/src/main.vit
VITTE_PACKAGE_PATH="$PWD/package" ./.bin/vitte run courses/advanced-math/lesson-01/project/vitte-advanced-math/src/main.vit
VITTE_PACKAGE_PATH="$PWD/package" ./.bin/vitte run courses/advanced-math/lesson-01/tests/numerical-tests.vit
```

The independent Python reference and the actual observed Vitte results are in
the technical audit. The numerical test program asserts exact integer values,
status codes, and relative tolerances for floating-point values.

## Watch the lesson

The 2 hour 30 minute target rendered to **2:29:20.633** (8,960.633 seconds),
39.367 seconds under target and within the requested 2:20–2:40 window. The
measured total includes 100 minutes 20.633 seconds of narration and 49 minutes
of timed learner exercises. The resulting videos were probed at 1920 × 1080,
30 fps. The captioned file contains an English `mov_text` subtitle track, and
the complete captioned MP4 decoded without FFmpeg errors.

The lesson is rendered locally with the scripts in
[`scripts/`](scripts/). The MP4 uses a genuine VHS recording of the Kepler
source being typed at normal playback speed and checked and run with the
repository compiler. English SRT and WebVTT subtitles are generated from the
same narration text. `lesson-01-captioned.mp4` includes an English selectable
subtitle track. The local macOS Samantha voice is synthetic; it is not a human
recording.

- [English SRT](video/lesson-01.en.srt) · [English WebVTT](video/lesson-01.en.vtt)
- [Thumbnail](video/thumbnail.png) · [animated preview](video/vitte-advanced-math-preview.gif)
- [YouTube description and chapters](video/youtube-description.en.md)

The generated full videos are `video/lesson-01.mp4` and
`video/lesson-01-captioned.mp4` in the local workspace. They are excluded
from Git because of their size; no public hosting destination was selected.
The thumbnail links to the repository-friendly animated preview in the root
README. Publish the MP4s as release assets or on a video host before adding a
public full-video link.

## Lesson sections

The target for this edition was 2 hours 30 minutes; the verified render is
2:29:20.633. The lesson covers
setup and project initialization; Math package discovery and source inspection;
arithmetic and checked overflow; constants and binary64 tolerance; powers and
roots; radians and degrees; exponentials and logarithms; domain errors and
debugging; then a Kepler orbit calculator, guided exercises, and recap. The
rendering script measures the generated narration and derives chapter
boundaries from the final audio and exercise intervals.

The installed system on the audit host reports an older compiler when invoked
as bare `vitte`; the recordings and tests use the explicit repository driver
`./.bin/vitte`. The lesson will not imply the PATH compiler is version 2.1.

## Recording state

VHS, FFmpeg, ffprobe, ImageMagick, and the local macOS English Samantha voice
are available on the production host. `record-typed-demo.py` types the actual
Kepler source at 80 ms per character, then checks and runs that newly typed
file. `render-video.py` synthesizes narration from this script, measures each
audio block, creates subtitles and chapter times, inserts the planned
hands-on exercise intervals, and renders both MP4s. The current host only has
a synthetic local voice; the output says so in the production notes. The
rendered duration and playback validation are taken from the generated files.

To regenerate after installing the listed local tools:

```sh
python3 courses/advanced-math/lesson-01/scripts/record-typed-demo.py
python3 courses/advanced-math/lesson-01/scripts/render-video.py
```

The MP4 files and transient render frames are local output and are ignored by
Git. The smaller thumbnail and GIF preview can be reviewed and published
separately.

## Local XTTS-v2 voice edition

The separate local Vincent-voice edition has been generated with the reference
recording at `~/voice-clone/voix-vincent.wav`. English narration comes from
`script.en.md`; XTTS-v2 runs from the existing `~/voice-clone/.venv` with
network access disabled. The original MP4 and Samantha narration remain
intact. The new edition reuses the original video stream and aligns each spoken
block and exercise pause to the saved timeline. The original video contains no
separate sound-effect track.

The measured WAV and MP4 duration is **2:29:20.633** (8,960.633 seconds),
matching the original video duration. FFmpeg decoded both video/audio streams
without errors. The captioned MP4 contains all 1,002 English cues; an extracted
subtitle round-trip preserved every cue's text. The captioned file uses a
generated SRT copy so the literal Vitte import example `#import <math/root>`
survives MP4 subtitle conversion. The source `video/lesson-01.en.srt` remains
unchanged.

First regenerate and listen to a short sample. After confirming the voice,
generate the aligned block WAVs, full narration WAV, and both MP4 variants:

```sh
~/voice-clone/.venv/bin/python courses/advanced-math/lesson-01/scripts/clone-vincent-voice.py --preview
~/voice-clone/.venv/bin/python courses/advanced-math/lesson-01/scripts/clone-vincent-voice.py --full
```

Outputs are in `video/vincent-voice/`: `preview.wav`, `block-01.wav` through
`block-13.wav`, `lesson-01-vincent.wav`, `lesson-01-vincent.mp4`,
`lesson-01-vincent-captioned.mp4`, and `lesson-01-vincent.en.srt`.
The WAV and MP4 files are excluded from Git because they contain the user's
voice and are large. `voice-generation.json` records the model, versions,
source-script hash, scene durations, and tempo adjustments without copying the
reference recording. The per-block JSON sidecars let the script reuse completed
blocks when their text and target duration have not changed.
