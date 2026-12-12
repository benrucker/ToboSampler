# What the VST3 is made of

Bebo Sampler is [TOBO SAMPLER](https://github.com/tobokegao/ToboSampler) (by tobokegao, GNU Affero General Public
License v3.0, see `LICENSE.txt`) made into a VST3: the original's JSFX runs inside the plugin, its sound code unchanged,
its panel in other colours and under another name. TOBO SAMPLER itself started from
[OtoSampler](https://github.com/tempma1n/OtoSampler) by tempma1n (AGPL-3.0). The whole is under the same licence. It is built with the
following, each under its own licence.

| Part | What it does here | Licence |
| --- | --- | --- |
| [ysfx](https://github.com/JoepVanlier/ysfx) | runs the JSFX (sound and panel) | Apache-2.0 |
| [WDL / EEL2 / LICE](https://www.cockos.com/wdl/) (inside ysfx) | the JSFX language and its drawing | zlib-style (Cockos) |
| [JUCE 8](https://juce.com) | the plugin shell and the window around the panel | AGPL-3.0 (or a commercial JUCE licence) |
| [VST3 SDK](https://github.com/steinbergmedia/vst3sdk) (inside JUCE) | the plugin format | GPL-3.0 (or the Steinberg VST3 licence) |
| [FFmpeg 8](https://ffmpeg.org) with libx264 | reads sound and video files, writes the exported video | GPL-3.0 (this build; the shared libraries next to the plugin) |
| [stb](https://github.com/nothings/stb) (inside ysfx) | reads the panel's pictures | MIT / public domain |
| Filter models from [Saike's JSFX](https://github.com/JoepVanlier/JSFX) (inside the JSFX) | the filter's eight models | MIT, see `LICENSE_Saike_filters.txt` |

The FFmpeg libraries are the unmodified `win64-gpl-shared` build from <https://github.com/BtbN/FFmpeg-Builds>; their
source is FFmpeg's own at the matching release. They can be replaced by any build of the same major versions.

VST is a registered trademark of Steinberg Media Technologies GmbH.
