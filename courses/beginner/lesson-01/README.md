# Vitte Programming for Beginners — Lesson 1

**Your First Program** · approximately 30 minutes · English narration with
English SRT and WebVTT subtitles.

This terminal-only lesson is for people who have never programmed before. It
introduces the Vitte command line, source files, compilation, values, basic
types, arithmetic, comparisons, conditions, and `while` loops. The recording
uses a terminal and Nano; it does not show an IDE.

## Watch and follow along

- [Lesson thumbnail](assets/thumbnail.png)
- [Finished MP4 video](video/lesson-01.mp4) (30:00, 1920×1080 at 30 fps,
  H.264/AAC; not uploaded to YouTube)
- [English subtitles (SRT)](subtitles/lesson-01.en.srt)
- [English subtitles (WebVTT)](subtitles/lesson-01.en.vtt)

The MP4 includes selectable captions. A burned-in caption version was not
rendered because this host's FFmpeg build lacks the subtitle rendering filter.
- [Full narration and recording script](script.en.md)

The compiled examples, expected output, exercises, and solutions are in this
directory. Pause before opening the solution files if you want to solve an
exercise yourself.

## Requirements

- A Vitte toolchain installed using the [official installation guide](https://vitte-lang.org/installation/).
- A terminal and a text editor. Nano is used in the recording; Vim and other
  plain-text editors work as well.
- Native compilation also requires the compiler's supported LLVM toolchain,
  host C compiler, linker, and runtime setup. Passing `vitte check` confirms
  source analysis; `vitte run` additionally builds and launches a native
  executable.

The checked-out compiler used to validate this lesson is `vittec
2.1_01.2026` on macOS arm64 with LLVM 23.1.8. This is evidence for that host
only; it does not establish that the lesson was run on Linux or Windows.

## Reproduce the lesson

From the repository root:

```sh
./courses/beginner/lesson-01/scripts/audit.sh
./courses/beginner/lesson-01/scripts/validate-examples.sh
./courses/beginner/lesson-01/scripts/record-terminal.sh
./courses/beginner/lesson-01/scripts/render-video.sh
./courses/beginner/lesson-01/scripts/validate-video.sh
```

Set `VITTE=/path/to/vitte` to select another compiler. `record-terminal.sh`
requires VHS and FFmpeg. `render-video.sh` also requires ImageMagick (`magick`)
to build the thumbnail from the official Vitte logo. `render-video.sh` uses the locally available macOS
`say` voice by default; set `VITTE_TTS_VOICE` and `VITTE_TTS_RATE` to select an
installed English voice and speech rate. No external speech or music service
is contacted. Terminal captures are made in an isolated `/tmp` workspace and removed after
a successful render. The renderer holds the last real terminal frame in each
chapter to match the narration timeline.
The final MP4 is 44.3 MiB and stays as a normal repository asset so the
README link resolves. GitHub documents a warning above 50 MiB and a hard limit
above 100 MiB; this render is below both thresholds. The uncompressed narration
WAV and temporary capture recordings are ignored. Set `VITTE_REGENERATE_AUDIO=1`
to regenerate voice and captions on a later render.

For a manual terminal session, follow [the complete timed narration
script](script.en.md). The host-specific command lookup shown in the recording
is macOS; equivalent PowerShell and Unix shell commands are in
[cross-platform notes](scripts/platform-commands.md).

## Exercise set

The starter files and separate solutions are numbered from 01 through 10.
Each exercise includes its objective, difficulty, suggested time, and hint in
[the exercise guide](exercises/README.md). Boundary cases for age, battery,
and heater decisions are run by the validation script.

## Verified language boundary

The [technical audit](technical-audit.md) records the source evidence used to
write this lesson. Examples are checked and natively run against the current
compiler; grammar acceptance alone is not treated as proof of LLVM lowering.
The examples avoid advanced features and external packages.
