# Bebo Sampler: building and testing

How to use the plug-in is in the [readme at the top of the repository](../README.md). This page is for working on it.

Bebo Sampler is [TOBO SAMPLER](https://github.com/tobokegao/ToboSampler) as a VST3 instrument. The original's JSFX runs
inside the plug-in with [ysfx](https://github.com/JoepVanlier/ysfx): the sound code is `ToboSampler.jsfx` at the top of
this repository, run as it is (the build changes only the panel's theme). Its panel is drawn by the same code with a dark theme, and a VIDEO dock beside it stands in
for REAPER's Video window. See [THIRD_PARTY.md](THIRD_PARTY.md) for credits and licences (AGPL-3.0, as the original).

## Building (Windows)

Needs the Visual Studio 2022 Build Tools (C++), git, and Python 3 with Pillow, numpy and scipy.

    fetch_deps.cmd
    build.cmd ToboSampler_VST3 Release
    install.cmd

- `fetch_deps.cmd` puts JUCE 8.0.9, ysfx (with `patches/ysfx.patch`), FFmpeg 8.1 (shared, the GPL build) and nasm in
  `deps\`. Nothing in `deps\` or `build\` is kept in the repository.
- `build.cmd <target> <configuration>` builds with the CMake and Ninja of the Build Tools. The bundle is
  `build\Release\ToboSampler_artefacts\Release\VST3\Bebo Sampler.vst3`. `build.cmd all Release` builds the tests too.
- `install.cmd` copies the bundle to `C:\Program Files\Common Files\VST3` (it asks for administrator rights).

## How it is put together

- `src/engine`: loads and runs the JSFX, passes MIDI, time and parameters to it, and decodes sample files with FFmpeg.
- `src/plugin`: the processor (one host parameter per JSFX slider, and after them the two video opacities), the window,
  the panel (the JSFX's own `@gfx` drawing and mouse handling), the VIDEO dock, and the compositor (`StageWindow`: one
  window for every sampler of the host, to pick, move and size their pictures).
- `src/video`: the monitor (the picture of the notes that sound now), the stage (the samplers of one host as layers of
  one picture, each with its place, look and layout), the capture (which frame each note showed, 120 times a second,
  the sampler's sound, and how the host moved the two opacities) and the export (H.264 + AAC).
- `tools/make_theme.py`: runs during the build. It recolours the original's panel plates from `gfx/`, draws the logo,
  and writes the themed copy of the JSFX's drawing code and texts that the plug-in loads. The sound code is not changed.
- The bundle holds, beside the plug-in, FFmpeg's DLLs (loaded from the bundle on first use), the JSFX and the themed
  pictures.

## MPE

The sampler's MIDI code (`handle_midi` in `ToboSampler.jsfx`, and the `mpe_*` functions before it) does it, so the
JSFX in REAPER plays MPE as well. A zone is there once RPN 6 says so; Live sends it when MPE Mode is turned on for the
device ([Ableton's notes for plug-in makers](https://ableton.github.io/plugins/mpe-support-plugins)). With MPE Mode
off Live sends every note on channel 1, so in Live a note on another channel also makes the lower zone (`mpe_auto`,
set in `Processor.cpp`), in case the RPN did not come. A VST3 has no way to tell Live that it plays MPE: the user
turns MPE Mode on.

A note's pressure and slide move what OPTIONS' PRESSURE and SLIDE say (sliders 143 and 144; `mpe_voice`), through the
ways in the LFOs have. Those two sliders are the plug-in's last two parameters, after the video opacities, so that
every parameter a project knows keeps its place (`Processor.cpp`).

## Tests

- `tobo_plugintest <media file> <output folder> [fast | hold [seconds]] [second=<media file>]`: opens the plug-in's
  window, loads the file, plays notes, clicks through the panel and the dock, captures takes and exports them, and
  writes pictures of the window and the exported videos to the output folder. It also makes a second sampler, stacks
  the two and exports them as one video (`second=` gives the second sampler a file of its own), and checks the
  layout (position, size, flip, grid) and the automated opacities in the exported pictures. It prints `ALL OK`
  when every check passes. `fast` leaves out the longer exports. `hold` loads the file and then keeps the window open
  (60 seconds if no number is given) to try things by hand.
- `tobo_headless <ToboSampler.jsfx> <sample file> <out.wav> [more sample files...]`: runs the engine without a window
  and writes what it played.
- `tobo_viewtest <ToboSampler.jsfx> [folder]`: checks the sample view without a window. It writes a minute of a beat,
  loads it, moves the pointer as a hand would, and checks the zoom (drag and wheel), the move along the sample, the
  flags and lines of S, L and R, START put on the first sample of a snare (and that a note then begins with it),
  and the time a frame takes while dragging. Then the slices: the two tabs, markers put, moved and removed with the
  pointer, which key plays which slice and where it stops (by the place of the playing head and by what is heard), that
  nothing of the next slice is heard in any engine, the pitch of a slice (PITCH, also while it sounds: the test's second
  file is a sine, and its pitch is measured), and that the state keeps the markers. It prints each check and exits
  with 0 when all of them pass.
- `tobo_mpetest <ToboSampler.jsfx> [folder] [ref=<a ToboSampler.jsfx from before MPE>]`: plays the sampler the MIDI an
  MPE host sends and measures the pitches that come out. It writes a sine, loads it, and checks the zone (RPN 6, in
  the order a VST3 host may send it too), that a member channel's pitch bend moves its own note only, the master
  channel's bend, pressure and slide (Off, and each setting of PRESSURE and SLIDE in the options, measured by level,
  filter, pitch, side and grain scan), the note-offs, a channel's next note, MONO, and that nothing hangs. With
  `ref=`, plain playing on one channel is compared sample for sample with the JSFX given.
- `tobo_hosttest <Bebo Sampler.vst3> [folder]`: loads the built bundle in JUCE's VST3 host and plays it MPE, the way
  a host hands it to a VST3 (a note with its channel; pitch bend, pressure and controllers as parameters).
- `tobo_bench <ToboSampler.jsfx> <sample file> [scale=1.0] [keys]`: prints how long a frame of the panel takes (at
  rest, with a knob turning, with the sample view zoomed and moved) and how long a block of sound takes.
- `tobo_shot <ToboSampler.jsfx> step...`: draws the panel without a window and writes pictures of it. The steps (a
  size, a file to load, mouse moves, keys, notes, a picture to write) are listed at the top of `tests/shot.cpp`.

Build them with `build.cmd tobo_plugintest Release` (or `tobo_headless`, `tobo_viewtest`, `tobo_mpetest`,
`tobo_hosttest`, `tobo_bench`, `tobo_shot`).
The window-less ones take the JSFX the build made for the plug-in, `build\Release\theme\ToboSampler.jsfx`, or the
original `ToboSampler.jsfx`.
