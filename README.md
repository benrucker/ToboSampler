# TOBO SAMPLER

![TOBO SAMPLER](docs/screenshot.png)

[日本語](README_ja.md)

TOBO SAMPLER is a REAPER JSFX sampler by Tobokegao, made mainly for YTPMV (and oto-MAD) videos: drop in an audio or video file, play it from the keyboard, and REAPER's Video window shows the part of the video that is playing.
It started from [OtoSampler](https://github.com/tempma1n/OtoSampler) V1.2 by tempma1n (AGPL-3.0), and has since diverged from it: it is not compatible with OtoSampler's sound or settings.

- Five engines: TAPE (as recorded), VOICE (pitch without changing the speed, PSOLA), BEATS (slices that follow the project tempo), SPECTRAL (for chords and pads) and GRAIN (granular).
- A filter with eight models, envelopes for the level, filter and pitch, vibrato, two LFOs and unison of up to 16 voices.
- An arpeggiator with 12 slots, a pattern editor with strumming, and a step table in the style of a tracker.
- Video: REAPER's Video window follows the part of the video the sampler is playing. Several notes can each get a cell of their own, and each new note can flip or turn its video. A script renders the project as a video.
- A dot-matrix waveform with S, L and R flags, tooltips on every control, an on-screen keyboard, and a window that can be resized.

The included scripts are mainly for video. Without them, TOBO SAMPLER still works as a normal sampler: drop a file onto its window and play notes (only the Open Sample button needs the video sync script).

The original author did not make this version.
Please send questions or bug reports through [Issues](https://github.com/tobokegao/ToboSampler/issues) in this repository, not to the original author.

## Demo

- YouTube: https://youtu.be/-zZgzf4ap80
- niconico: https://www.nicovideo.jp/watch/sm47130871

## Requirements

- REAPER 6.74 or later. Tested with REAPER 7.86 on Windows 11 (other systems have not been tested).
- For video: any video format REAPER can open. Tested formats: MP4, MOV, MKV, WebM and AVI.

## Installation

### With ReaPack

This requires [ReaPack](https://reapack.com/) in REAPER.

1. In REAPER, choose Extensions > ReaPack > Import repositories..., paste this URL and click OK:
   `https://github.com/tobokegao/ToboSampler/raw/main/index.xml`
2. Choose Extensions > ReaPack > Browse packages..., type `TOBO SAMPLER` in the Filter box, right-click the package, choose Install, and click Apply.

ReaPack puts the plug-in in `Effects/ToboSampler/Instruments/` and the three scripts in `Scripts/ToboSampler/Instruments/`, and adds the scripts to the Action List.

### Manual installation

1. Download the ZIP file from [Releases](https://github.com/tobokegao/ToboSampler/releases/latest).
2. In REAPER, choose Options > Show REAPER resource path in explorer/finder...
3. Copy the `Effects` and `Scripts` folders from the ZIP file into the folder that opens, merging them with the existing `Effects` and `Scripts` folders (do not replace the existing folders).
   The plug-in goes to `Effects/ToboSampler/` and the scripts to `Scripts/ToboSampler/`.
   Keep the `gfx` folder next to `ToboSampler.jsfx`: the plug-in loads its pictures from it.
4. Choose Actions > Show action list..., click New action > Load ReaScript..., and load the three scripts in `Scripts/ToboSampler/`.

## Quick start

If you only use audio files and drop them onto the window, you can skip steps 1 and 2.

1. In Actions > Show action list..., run the action `ToboSampler_sync_at_startup.lua` once.
   It starts video sync now and whenever REAPER starts. Run it again to stop syncing at startup.
2. Choose View > Video to open the Video window. Right-click inside it and choose Performance tweaks (experimental) > Video cache > All media and video FX are not cached.
   With REAPER's default setting, the video runs about 1 second ahead of the audio during playback.
3. Add "JS: TOBO SAMPLER" to a track's FX chain.
4. Drop an audio or video file onto the plug-in window.
5. Play notes on the track (MIDI items, a MIDI keyboard with the track record-armed and input monitoring on, or the on-screen keyboard).

## Loading a sample

- Drop a file onto the window, or click Open Sample (or the empty waveform) to choose one.
  Open Sample needs the video sync script (`ToboSampler_video_sync.lua`) to be running. Otherwise, the window shows "DROP A FILE HERE (OR RUN THE SYNC SCRIPT)".
- Tested formats: WAV (16-bit, 24-bit and 32-bit float), AIFF, FLAC, MP3, OGG, Opus and M4A, and the audio of MP4, MOV, MKV, WebM and AVI files.
- Files are analyzed in the background. The sound may drop out briefly while a file loads (in tests, opening an MP4 took about 0.15 seconds).
- The project saves the file's path. If the file cannot be read, the window shows "COULD NOT READ THE FILE" and keeps the sample that was loaded before.
- AUTO ROOT sets ROOT KEY from the pitch of the sample.

## Controls

- Every control has a tooltip: rest the pointer on it to see what it does.
- Knobs: drag up or right to raise the value, down or left to lower it. Hold Shift while dragging for fine steps (octave steps on PITCH). The mouse wheel also works, and a double-click resets the value.
- Right-click a knob to type a value, then press Enter (or click elsewhere). Units are optional (for example `40ms`, `0.1 s`, `-3`, `C4`).
- Waveform: click to set START and play from there. Ctrl+click sets a loop of one period (one cycle of the waveform) at that point and turns LOOP on. The periods come from the pitch marks found when the sample loads (their count is shown under the waveform). A loop is at least 64 samples long, so a high-pitched sample gets a loop of two or more periods. Sounds without a clear pitch, such as noise or drums, have no reliable marks.
- Flags: click S to play without moving START. Drag S, L or R to move START, the loop start or the loop end. L and R snap to the nearest pitch mark. A note plays from START and then repeats the loop, so put S on L to hear only the loop.
- Envelope graphs: drag their points. Hold Shift for fine steps, or double-click a point to reset it.
- The keyboard button shows the on-screen keyboard. The options button holds ANIMATIONS, VIDEO TRACKS and NOTE TURN, and POLY, STEAL, SAME NOTE and ANTI-ALIAS.
- Resizing the window scales the whole interface.

REAPER takes some keys even when the plug-in window has the focus: Space starts playback, Esc closes the plug-in window and Delete deletes the selected items.
To send these keys to the plug-in instead (for example, while typing a value), click the + button at the top of the plug-in window and turn on "Send all keyboard input to plug-in".

All 142 parameters can be automated.

## Engines

The menu above the engine panel chooses how the sample is played.

- TAPE: as recorded. The pitch changes the speed.
- VOICE: for voices. The pitch changes without changing the speed (PSOLA). FLATTEN and FORMANT shape the voice.
- BEATS: for loops and beats. Slices follow the project tempo.
- SPECTRAL: for chords and pads. TONE, STRETCH and ODD / EVEN shape the harmonics.
- GRAIN: plays the sample as overlapping grains. Its controls (SCAN, density, length, window and others) are on the MOD page, and the grains appear on the waveform.

## Sound

- FILTER: eight models (Moog 4-pole, Ladder 2-pole, Steiner, Pillow, Rect, Shriek 4-pole, MS-20 and nlSVF), with CUTOFF, RESONANCE, MORPH, key tracking and an envelope of its own. Higher filter quality settings use more CPU.
- The tabs under the waveform (AMP, FILTER, PITCH, VIB, LFO 1 and LFO 2) show the envelopes, the vibrato and the LFOs. The envelopes have HOLD and curves.
- LFO 1 and LFO 2: each one moves a target (pitch, volume, pan, cutoff, resonance, morph, the grain controls or the loop position), free or in time with the project, with a delay and a rise.
- UNISON: up to 16 voices a note, with detune, stacking in octaves and fifths, width and blend.
- PLAY: bend range, glide and mono. In mono, letting go of the key that is playing goes back to the most recent key still held, as on a mono synth.
- In the options: POLY (up to 32 notes at once), STEAL (which note gives way), SAME NOTE and ANTI-ALIAS.

## Second page (MOD)

![The second page](docs/screenshot_mod.png)

The MOD button (next to Open Sample) switches the lower half of the window to the second page. Click it again to go back.
The settings on the second page stay in effect while the first page is shown.

- VELOCITY and NOTE: curves for how velocity and the key change the level.
- GRAIN: the granular engine's controls (click the GRAIN tag to turn the engine on).
- ARP: the arpeggiator (click the ARP tag to turn it on).

### Arpeggiator

When it is on, the held keys play one at a time.

- 12 slots, each with its own settings. SLOT chooses the one that plays and is edited.
- SHAPE: Up, Down, Up/Down and other orders, Chord, several random orders, Played (the order the keys were pressed) and Pattern.
- RATE (a note value, triplet, dotted, or in Hz), TRANSPOSE, OFFSET, REPEATS, GATE and CHANCE, LATCH and THRU, ways to start again (RETRIGGER), and a velocity that moves towards a target.
- While the project plays, the steps follow its beat grid. Random orders and CHANCE play the same way every time you render.
- The graph shows the steps of the slot that plays, and the step that is playing is orange.

**Pattern editor** (set SHAPE to Pattern, then click PATTERN): a grid where a row is a held key (0 = the lowest) and a column is a step.

- Double-click to add an event, drag to move it or change its length, and double-click it to remove it.
- ACCENT: double-click a step to accent the events that start on it.
- STRUM: double-click to add a region; the notes that start together in it come one after another (up: lowest first, down: highest first).
- LENGTH sets the pattern's length in steps, and WRAP decides what happens to rows past the held keys.

**Step table** (ARP TABLE, the TABLE button): a table in the style of a tracker. There are 32 tables, and each slot chooses the one it uses.

- A row is a step: VOL (the level of the step's notes, 0 = silent), TSP (transpose in semitones) and two command columns.
- Commands (a help line on the TABLE view says what the cell you point at does):
  - Jumps: A (go to another table), B (sometimes hop), H (hop to a row)
  - Pitch: C (cycle a chord of up to 7 notes), L (slide), P (pitch bend), V (vibrato)
  - Playing: D (delay), K (stop), R (retrigger), E (level envelope), O (pan)
  - Sample position: X (where the notes start), F (shift where the sounding notes play)
  - Z: repeat the command before it with a random amount
- PITCH (FAST, TICK, STEP or DRUM) sets how P, V and L move. ROWS chooses whether a row is an arpeggiator step or a number of ticks (with a groove and a tempo). TIE changes the pitch and level of the sounding note instead of starting a new one.
- With video, C also applies NOTE TURN to each note it plays (see [NOTE TURN](#note-turn)).

## Video

### Video sync

When the loaded file is a video, the sync script (`ToboSampler_video_sync.lua`) places it on a track named "TOBO video" at the top of the project, with its volume turned down.
It shifts the item so the Video window shows the frame the sampler is playing: at the play position during playback, or at the edit cursor when stopped.
When no note is playing, the last frame stays on screen.
In tests, the video stayed within one frame of the audio.

### Chord video

By default, the Video window shows the video of the newest note. To see every note of a chord, open the options and set VIDEO TRACKS to 2 or more (up to 16). The setting is saved with the project.

At 2 or more, the sync script makes a folder track "TOBO video" with one track per cell ("TOBO video 1", "TOBO video 2", ...), and a video processor on the folder shows the cells as a grid.

- A note takes the first free cell when it starts and keeps it until it stops sounding.
- When all cells are taken, a note that has already been released gives its cell to the new note. If all notes are still held, the new note gets no video.
- A cell keeps its last frame after its note stops. Cells that have not been used yet are black.
- Rendering with the script renders the grid too (as a folder track "TOBO video (rendered)").
- With large videos (such as 1080p) and many video tracks, REAPER may stutter during playback.
- With 2 or more video tracks, a render can be up to about 56 minutes long (with one, about 7 hours).

### NOTE TURN

In the options, NOTE TURN makes each new note mirror its video (FLIP) or turn it 90 degrees (RIGHT, LEFT; cropped to fill the frame). The C command of the step table applies NOTE TURN to each note of the chord it cycles.

### Rendering a video

1. Choose File > Render..., choose a video format (for example MP4) and the range to render, and click Save settings.
2. In Actions > Show action list..., run the action `ToboSampler_render_video.lua`.

The script first runs a dry run: REAPER plays through the project without writing a file while the plug-in logs which video frames are played.
It then places video items that match the log on a track named "TOBO video (rendered)" at the top of the project, and renders the project with your saved render settings.

- After the dry run, REAPER's render window stays open showing "Finished". You can close it, or turn on "Auto-close all render windows when finished" in the Render dialog.
- After rendering, the rendered items stay visible during playback. If you edit the project or play the sampler while stopped, they are hidden and live video sync resumes. The script makes them again each time you render.
- Always render with this script: File > Render... alone does not sync the video to the sampler.
- For FFmpeg video formats, the frame rate comes from the render settings; otherwise, from the project settings.
- In tests, every frame matched the source video within one frame. When the sampler plays a video faster than normal speed, the offset can be up to the number of source frames that pass during one output frame (REAPER's render timing varies by about 20 ms).

## Troubleshooting

- **The video runs about 1 second ahead of the audio during playback:** right-click the Video window and choose Performance tweaks (experimental) > Video cache > All media and video FX are not cached.
- **The video does not follow the audio:** run `ToboSampler_video_sync.lua` (or run `ToboSampler_sync_at_startup.lua` once).
- **The window says "the pictures are missing":** put the `gfx` folder next to `ToboSampler.jsfx`.
- **Space starts playback or Esc closes the window:** turn on "Send all keyboard input to plug-in" in the + menu of the plug-in window.
- **"COULD NOT READ THE FILE":** the file was moved or deleted, or REAPER cannot open it.
- **The "TOBO video" tracks are covered by other video tracks:** the TOBO tracks are at the top of the project, so they are shown when Project settings > Video is set to "Items in lower numbered tracks replace higher" (the default).
- **REAPER stutters during playback with VIDEO TRACKS above 1:** use fewer video tracks, or a smaller copy of the video file.
- **Two TOBO SAMPLER instances with videos in one project show mixed video:** use only one TOBO SAMPLER with video per project; instances share one video sync.

## What is in this repository

- `ToboSampler.jsfx`, `gfx/`: the plug-in and its pictures.
- `ToboSampler_video_sync.lua`, `ToboSampler_render_video.lua`, `ToboSampler_sync_at_startup.lua`: the scripts for video.
- `index.xml`: the ReaPack index.
- `tools/`: scripts that build the ReaPack index and the ZIP file.
- `docs/`: the pictures in this readme.

## Credits

- OtoSampler: tempma1n (AGPL-3.0)
- Filter models: ported from Saike's FM Filter 2 and protosynth ([JoepVanlier/JSFX](https://github.com/JoepVanlier/JSFX)), under the license in [LICENSE_Saike_filters.txt](LICENSE_Saike_filters.txt)
- Logo lettering: outlines of QuickExpress by Gray Graphics (the font file is not included)

## Acknowledgements

The envelope curves, LFOs, unison, arpeggiator and granular controls are inspired by Serum 2. The ARP TABLE (the step table) is inspired by the tables of Little Sound Dj (LSDj). TOBO SAMPLER contains no code, presets, samples or graphics from either.

## Trademarks

Serum and Serum 2 are products of Xfer Records. Little Sound Dj (LSDj) is software by Johan Kotlinski. Game Boy is a trademark of Nintendo. All other product names are the property of their respective owners. TOBO SAMPLER is an independent project and is not affiliated with, endorsed by, or sponsored by Xfer Records, Johan Kotlinski or Nintendo.

## License

[GNU Affero General Public License v3.0](LICENSE), the same as the original.
Modified by Tobokegao from November to December 2026.
