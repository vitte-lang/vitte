# Vitte Math: one-hour video lesson

This production contains one continuous English chapter, with visual scene changes and five timed learner exercises. The finished lesson is designed for 60 minutes: 47 minutes of narration and 13 minutes of exercise time. It demonstrates the checked-in Vitte Math examples and Kepler solver, and includes a real terminal recording from the repository.

## Regenerate

Requirements on the production Mac:

- FFmpeg with `ffmpeg` and `ffprobe` on `PATH`.
- Python dependencies in `~/voice-clone/.venv`, including the locally installed Coqui TTS XTTS-v2 model, PyTorch, and Pillow.
- The approved reference recording at `~/voice-clone/voix-vincent.wav`.
- The Vitte compiler and local Math package used by `courses/advanced-math/lesson-01/scripts/validate-examples.sh`.

From the repository root:

```sh
sh out/video/render.sh
```

The command synthesizes the English narration locally from the approved voice reference, composes the narration and exercise pauses to exactly 3,600 seconds, writes English SRT and WebVTT subtitles, validates the lesson examples with the real compiler, renders and assembles the scenes, and verifies the finished MP4 with FFprobe and a complete audio/video decode. XTTS is run offline; the script does not upload the reference voice or other media. Completed narration blocks are reused only when their text hash and model match.

Edit `scenario.en.md` to change the narration. Preserve its single `##` chapter heading and five `[[PAUSE seconds|prompt]]` markers totaling 780 seconds, or change the timing constants and storyboard deliberately. Visual scene beats live in `storyboard.json`. Then rerun `sh out/video/render.sh`.

## Deliverables

- `tutoriel-vitte-math-1080p.mp4` — 1920 × 1080 at 30 fps, one embedded chapter, cloned Vincent narration, and embedded English captions.
- `narration.wav` — mastered mono 24 kHz voice track with level normalization and fades.
- `sous-titres.en.srt` and `sous-titres.en.vtt` — English captions.
- `scenario.en.md` — the one-hour narration script and exercise prompts.
- `storyboard.json` — the single-chapter visual plan.
- `generate_narration.py`, `render_tutorial.py`, and `render.sh` — generation and rendering source.
- `production-report.json`, `timeline.json`, `chapters.md`, and `chapters.ffmeta` — measured duration, QC evidence, and chapter metadata.

## Resolution and scope

The available real terminal capture is 1920 × 1080. The final lesson is rendered at 1080p. A 4K export is omitted because upscaling this source would not add detail and would consume substantial additional storage; no 4K result is claimed as verified.

The MP4 and WAV are local generated artifacts and are excluded from Git. The source script, storyboard, and reproducible generation scripts are kept in the repository. No music or sound effects are added.
