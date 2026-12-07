# Bebo Sampler (the VST3)

[TOBO SAMPLER](https://github.com/tobokegao/ToboSampler) as a VST3 instrument, for Ableton Live 11 and later (and any
other VST3 host). The original's JSFX runs inside the plugin: the sound code is the file in this repository, unchanged.
Its panel is drawn by the same code in a dark theme, and a VIDEO dock beside it stands in for REAPER's Video window.
See `THIRD_PARTY.md` for credits and licences (AGPL-3.0, as the original).

## Video in a host that has no video

- **Preview**: the VIDEO dock shows the picture the sampler is playing (POP OUT puts it in a window of its own).
- **Capture**: NEW CAPTURE arms a pass; press play in the host, let the part run, press stop. The plugin keeps what
  each note showed, and the sound it made.
- **Export**: EXPORT MP4 writes the take (H.264 + AAC). The sound is the sampler's own output, another audio file
  (a mix exported from Live, for the whole song), or none. The saved file can be dragged from the dock into Live.

## Building (Windows)

Needs the Visual Studio 2022 Build Tools (C++), git, and Python 3 with Pillow, numpy and scipy (the theme is made
from the original panel at build time by `tools/make_theme.py`).

    fetch_deps.cmd
    build.cmd ToboSampler_VST3 Release
    install.cmd

`install.cmd` copies `Bebo Sampler.vst3` to `C:\Program Files\Common Files\VST3` (it asks for administrator rights).
`build.cmd tobo_plugintest Release` builds a test that runs the plugin with a media file and writes pictures of its
window and exported videos: `tobo_plugintest <media file> <output folder> [fast]`.
