# Vitte Math: a university-level ODE exercise

This lesson implements the fixed-step classical Runge–Kutta method of order four in Vitte for

\[
y''(x)=y(x),\qquad y(0)=0,\qquad y'(0)=1.
\]

It compares the numerical state with `sinh(x)` and `cosh(x)`, measures endpoint error on four refined grids, checks the observed fourth-order ratios, and tracks the invariant `y′² − y² = 1`. The executable prints a compact summary rather than logging each integration step.

## Outputs

- `chapter-1-exercise-1-1080p.mp4` — 1920 × 1080, 30 fps, English narration, and selectable English captions embedded in the MP4.
- `narration.wav` — 24 kHz mono narration synthesized with local XTTS-v2 from `~/voice-clone/voix-vincent.wav`.
- `subtitles.srt` and `subtitles.vtt` — English captions.
- `script.md` and `storyboard.md` — narration and scene plan.
- `source/exercise-1.vit` — the Vitte numerical solver and verification program.
- `source/mistyped-exercise.vit` — a separate typo fixture used for the real compiler diagnostic scene.
- `render_video.py` and `generate_narration.py` — rendering and speech-generation sources.
- `frames/` and `thumbnail.png` — generated scene artwork and preview.
- `evidence/` — compiler version, successful check, actual run output, and expected typo diagnostic.

The video’s editor-like code view is rendered from the Vitte source. It is not a recording of a VS Code desktop. Its terminal panel uses output captured from real local `vittec` commands.

## Regenerate

From the Vitte repository root, run:

```sh
out/video/chapter-1-exercise-1/render.sh
```

The script requires the repository’s `.bin/vitte`, the `package/` tree, `ffmpeg`, `ffprobe`, and the local XTTS-v2 environment at `~/voice-clone/.venv`. Python packages are Pillow, Coqui TTS, PyTorch, and the dependencies installed in that environment. XTTS model downloads are disabled during generation; the model must already be cached locally. The script reads only `~/voice-clone/voix-vincent.wav` as its voice reference.

The Vitte Math API and the solver are checked and run before rendering. The typo fixture is expected to fail with E0501. The script then generates narration, SRT/VTT, the 23 scene frames, and the MP4 with embedded captions.

## Verified result

On Vitte 2.1_01.2026, the current source passes `vitte check` and `vitte run`. At x=3, endpoint errors for 24, 48, 96, and 192 steps are approximately `5.54096e-05`, `3.64673e-06`, `2.33895e-07`, and `1.48089e-08`. Refinement ratios are approximately `15.1943`, `15.5913`, and `15.7942`. The maximum observed invariant drift at 192 steps is approximately `3.87246e-11`.

Precept was not found in the repository or on PATH during the earlier audit, so this lesson uses the verified Vitte compiler and local media tools directly.
