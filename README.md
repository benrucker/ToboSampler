# Bebo Sampler

**Bebo Sampler is a port of [TOBO SAMPLER](https://github.com/tobokegao/ToboSampler) by Tobokegao to VST3, for Ableton Live.** The original is a JSFX sampler for REAPER. This port has the same sound and the same controls. I thought it would be fun to give it a new look while porting it, so the panel has a dark theme and a logo of its own.

![Bebo Sampler](docs/bebo_sampler.png)

Bebo Sampler is a VST3 sampler for Ableton Live 11 and later, made mainly for YTPMV (and oto-MAD) videos: load an audio or video file, play it from the keyboard, and the VIDEO dock in the plug-in window shows the part of the video that is playing. When the part is right, capture a pass of the song and export it as an MP4.

The port is of TOBO SAMPLER 0.1.2, which itself started from [OtoSampler](https://github.com/tempma1n/OtoSampler) V1.2 by tempma1n (AGPL-3.0).
The sound is the original's: the plug-in runs the original's `ToboSampler.jsfx` inside itself. The panel has every control of the original in the same place, in a dark theme (the build changes only the panel's colours, pictures and a few texts). One thing is added to the original's sound code here: [slice mode](#controls).
Live has no video window that a plug-in can drive, so the plug-in has a preview and an export of its own.

- Five engines: TAPE (as recorded), VOICE (pitch without changing the speed, PSOLA), BEATS (slices that follow Live's tempo), SPECTRAL (for chords and pads) and GRAIN (granular).
- A filter with eight models, envelopes for the level, filter and pitch, vibrato, two LFOs and unison of up to 16 voices.
- An arpeggiator with 12 slots, a pattern editor with strumming, and a step table in the style of a tracker.
- Video: the VIDEO dock follows the part of the video the sampler is playing. Several notes can each get a cell of their own (in a grid of the columns and rows you choose), and each new note can flip or turn its video. A sampler's picture can be moved and sized in the frame. The samplers of a Live Set are layered into one picture, and one compositor window shows them all, to place each of them by hand. The opacity of each layer and of the whole picture can be automated. A capture of a pass exports as an MP4 (H.264 + AAC).
- Slice mode: markers on the waveform cut the sample into up to 64 slices, and the keys from middle C up play them one by one.
- A waveform drawn as clips on a timeline track, cut at its S, L and R flags, with a ruler and a playhead for each voice, which zooms in down to single samples, tooltips on every control, an on-screen keyboard, and a window that can be resized.

Neither Tobokegao nor tempma1n made this port. Please do not send them questions or bug reports about it.

To use the sampler in REAPER, get the original from [tobokegao/ToboSampler](https://github.com/tobokegao/ToboSampler). This repository still holds the original's files as they were at 0.1.2, and [README_ja.md](README_ja.md) is the original's readme (in Japanese, for REAPER).

## Demo

These show the original TOBO SAMPLER in REAPER. Bebo Sampler has the same sound and the same controls.

- YouTube: https://youtu.be/-zZgzf4ap80
- niconico: https://www.nicovideo.jp/watch/sm47130871

## Requirements

- Windows 10 or 11, 64-bit. There is no macOS build.
- Ableton Live 11 or later. Tested with Live 11 Suite 11.3.43 on Windows 10. Other VST3 hosts should work, but only Live has been tested.
- To build it: the Visual Studio 2022 Build Tools (with "Desktop development with C++"), Git, and Python 3 with Pillow, numpy and scipy.

## Installation

There is no download of the built plug-in yet: it is built from this repository. The three scripts are in the `vst3` folder.

1. Get the build tools listed under Requirements. For the Python packages: `pip install pillow numpy scipy`.
2. In a command prompt, in the `vst3` folder, run:

       fetch_deps.cmd
       build.cmd ToboSampler_VST3 Release
       install.cmd

   - `fetch_deps.cmd` downloads JUCE, ysfx, FFmpeg and nasm into `vst3\deps` (about 430 MB).
   - `build.cmd` builds `Bebo Sampler.vst3` in `vst3\build\Release\ToboSampler_artefacts\Release\VST3`. The dark theme is made from the original's panel during the build.
   - `install.cmd` copies it to `C:\Program Files\Common Files\VST3` (Windows asks for administrator rights). Close Live first if the plug-in is loaded in it.
3. In Live, open Preferences (Settings in Live 12) > Plug-Ins, turn on "Use VST3 Plug-In System Folders" and click Rescan.
4. Bebo Sampler is in Live's browser under Plug-Ins > VST3 > Bebo.

To install by hand, copy the whole `Bebo Sampler.vst3` folder: it holds the plug-in, FFmpeg's libraries, the sampler's code and the pictures of the panel.

## Quick start

1. Drag Bebo Sampler from the browser onto a MIDI track.
2. Drop an audio or video file onto the plug-in window, or click Open Sample.
3. Play notes on the track (MIDI clips, a MIDI keyboard with the track armed, or the plug-in's on-screen keyboard).
4. With a video file, the VIDEO dock on the right shows the picture of the notes.
5. To make a video: click ARM CAPTURE, play the song in Live, stop, and click EXPORT MP4.

## Loading a sample

- Drop a file onto the window, or click Open Sample (or the empty waveform) to choose one.
- The plug-in reads files with FFmpeg. Open Sample lists WAV, AIFF, FLAC, MP3, OGG, Opus, M4A, AAC, WMA and WavPack, and the audio of MP4, MOV, M4V, MKV, WebM, AVI, WMV, MPEG and FLV files. Testing so far has used MP4 files.
- Files are analyzed in the background.
- The Live Set saves the file's path, not the file. If the file cannot be read, the window shows "COULD NOT READ THE FILE" and keeps the sample that was loaded before.
- AUTO ROOT sets ROOT KEY from the pitch of the sample.

## Controls

- Every control has a tooltip: rest the pointer on it to see what it does.
- Knobs: drag up or right to raise the value, down or left to lower it. Hold Shift while dragging for fine steps (octave steps on PITCH). The mouse wheel also works, and a double-click resets the value.
- Right-click a knob to type a value, then press Enter (or click elsewhere). Units are optional (for example `40ms`, `0.1 s`, `-3`, `C4`).
- Waveform: drag down to zoom in and up to zoom out, and drag left or right to move along the sample. The place under the pointer stays under it, so point at a hit and drag down until its first samples can be seen (zoomed in all the way, each sample is a dot). The mouse wheel zooms as well, and Shift + wheel or a sideways wheel moves along the sample. While zoomed in, a strip under the waveform shows which part of the sample is on the screen, and it can be dragged. A new sample is shown whole.
- Double-click the waveform to set START there and play from it; keep the button down to drag START on. Ctrl+click sets a loop of one period (one cycle of the waveform) at that point and turns LOOP on. The periods come from the pitch marks found when the sample loads (their count is shown under the waveform). A loop is at least 64 samples long, so a high-pitched sample gets a loop of two or more periods. Sounds without a clear pitch, such as noise or drums, have no reliable marks.
- Flags: click S to play without moving START. Drag S, L or R, by the flag or by its line on the waveform, to move START, the loop start or the loop end. The display shows the time while dragging. A flag whose marker is outside the view waits at that end of the view, dimmed; drag it to bring the marker in. Hold a marker at an end of the view and the view moves along. L and R snap to the nearest pitch mark. A note plays from START and then repeats the loop, so put S on L to hear only the loop.
- Tabs: the two tabs at the left of the waveform choose what it is for. RANGE is the view described above, with START and the loop. SLICE cuts the sample into slices, and the keys play them one by one.
- SLICE: double-click the waveform to put a marker there; keep the button down to drag it on. A slice runs from its marker to the next one, and the slices are numbered in the order of their time. Middle C (C4 in the plug-in, C3 in Live's piano roll) plays slice 1, the key above it slice 2, and so on, for up to 64 slices. A slice sounds while its key is held and stops at the next marker; the last slice runs to the end of the sample. Keys below middle C and keys above the last slice play nothing. Click a marker's flag to hear its slice, drag the flag or its line on the waveform to move it (it stops before its neighbours, so the slices keep their keys), and double-click the flag to remove it.
- Every slice plays at the sample's own pitch, whichever key it is on. PITCH and FINE (and the pitch wheel) move the pitch of all slices, also while one sounds: automate Pitch (st) to repitch them. ROOT KEY is not used. The engine, the envelopes, the filter, the LFOs and unison work on a slice as on any note. START, LOOP and XFADE are not used in SLICE and are dimmed. The tab and the markers are saved with the Live Set and with presets; loading another file removes the markers.
- Envelope graphs: drag their points. Hold Shift for fine steps, or double-click a point to reset it.
- The keyboard button shows the on-screen keyboard. The options button holds ANIMATIONS, VIDEO TRACKS and NOTE TURN, POLY, STEAL, SAME NOTE and ANTI-ALIAS, and PRESSURE and SLIDE (see [MPE](#mpe)).
- Resizing the window scales the whole interface. The strip between the panel and the VIDEO dock folds the dock away.

The plug-in takes keys only while you type a value (and Esc, to close its options). All other keys go to Live, so Space still starts and stops playback while the plug-in window has the focus.

All 146 parameters can be automated: the sampler's 144, and the two video opacities (Video Opacity and Video Master Opacity, see [Stack](#stack)). Live does not list this many parameters on the device by itself: click Configure on the device, then touch a control in the plug-in window to add it.

## Engines

The menu above the engine panel chooses how the sample is played.

- TAPE: as recorded. The pitch changes the speed.
- VOICE: for voices. The pitch changes without changing the speed (PSOLA). FLATTEN and FORMANT shape the voice.
- BEATS: for loops and beats. Slices follow Live's tempo.
- SPECTRAL: for chords and pads. TONE, STRETCH and ODD / EVEN shape the harmonics.
- GRAIN: plays the sample as overlapping grains. Its controls (SCAN, density, length, window and others) are on the MOD page, and the grains appear on the waveform.

## Sound

- FILTER: eight models (Moog 4-pole, Ladder 2-pole, Steiner, Pillow, Rect, Shriek 4-pole, MS-20 and nlSVF), with CUTOFF, RESONANCE, MORPH, key tracking and an envelope of its own. Higher filter quality settings use more CPU.
- The tabs under the waveform (AMP, FILTER, PITCH, VIB, LFO 1 and LFO 2) show the envelopes, the vibrato and the LFOs. The envelopes have HOLD and curves.
- LFO 1 and LFO 2: each one moves a target (pitch, volume, pan, cutoff, resonance, morph, the grain controls or the loop position), free or in time with the song, with a delay and a rise.
- UNISON: up to 16 voices a note, with detune, stacking in octaves and fifths, width and blend.
- PLAY: bend range, glide and mono. In mono, letting go of the key that is playing goes back to the most recent key still held, as on a mono synth.
- In the options: POLY (up to 32 notes at once), STEAL (which note gives way), SAME NOTE and ANTI-ALIAS, and what a note's pressure and slide do (PRESSURE and SLIDE, see [MPE](#mpe)).

## MPE

Bebo Sampler plays MPE (from an MPE controller or an MPE clip): each note's own pitch bend bends that note only.

- Turn it on in Live, once for the device: open the menu of the device's title bar (right-click the title bar, or click its "..." button) and choose Enable MPE Mode. The title bar then shows MPE. Live cannot tell by itself that a VST3 plays MPE, so this step is needed; Save as Default Configuration in the same menu keeps it on for new Bebo Samplers.
- A note's own bend has a range of 48 semitones up and down, which is what Live and MPE controllers use. The BEND knob is still the range of the ordinary pitch wheel, which bends all notes.
- Each note has a channel to itself, so its note-off ends only that note, and a note that is fading out keeps its bend when the next note starts.
- Pressure and slide do nothing until you say what they move, in the options (both are Off to begin with, and saved with the project):
  - PRESSURE: Volume (a note pressed all the way is twice as loud, +6 dB), Cutoff (the filter opens by up to 3 octaves; the FILTER must be on) or Vibrato (up to 50 cents each way, at VIB's RATE).
  - SLIDE: Cutoff (up to 3 octaves, the FILTER on), Pan (from left at the bottom to right at the top; a note that has not been slid is in the middle) or Grain Scan (up to 100 % more SCAN, in the Grain engine).
  - Each moves its own note only, by a fixed amount. They add to what the LFOs and the envelopes do.
  - Without MPE, PRESSURE follows aftertouch: a key's own (polyphonic aftertouch) moves that key, the channel's moves all notes. SLIDE follows CC 74, for all notes.
- Notes the arpeggiator plays do not follow a key's own bend (with THRU on, the keys themselves do).
- With MPE Mode off, Live does not send the notes' own bends to a plug-in at all.

## Second page (MOD)

![The second page, with the on-screen keyboard](docs/bebo_sampler_mod.png)

The MOD button (next to Open Sample) switches the lower half of the panel to the second page. Click it again to go back.
The settings on the second page stay in effect while the first page is shown.

- VELOCITY and NOTE: curves for how velocity and the key change the level.
- GRAIN: the granular engine's controls (click the GRAIN tag to turn the engine on).
- ARP: the arpeggiator (click the ARP tag to turn it on).

### Arpeggiator

When it is on, the held keys play one at a time.

- 12 slots, each with its own settings. SLOT chooses the one that plays and is edited.
- SHAPE: Up, Down, Up/Down and other orders, Chord, several random orders, Played (the order the keys were pressed) and Pattern.
- RATE (a note value, triplet, dotted, or in Hz), TRANSPOSE, OFFSET, REPEATS, GATE and CHANCE, LATCH and THRU, ways to start again (RETRIGGER), and a velocity that moves towards a target.
- While Live plays, the steps follow its beat grid. Random orders and CHANCE play the same way on every pass.
- The graph shows the steps of the slot that plays, and the step that is playing is highlighted.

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

The VIDEO dock on the right of the window does five things: it shows the picture, it sets how this sampler is layered with the other Bebo Samplers of the Live Set, it sets where this sampler's picture is in the frame, it captures a pass of the song, and it exports that pass as a video file. The [Compositor](#compositor) is a separate window that does the same for all samplers at once.

### Preview

- When the loaded file is a video, the dock shows the frame the sampler is playing. When no note is playing, the last frame stays on screen.
- POP OUT opens the compositor: one window for all samplers, where every sampler's picture can be picked, moved and sized (see [Compositor](#compositor)).
- Under the picture are the file's name, its size and frame rate, and how the notes are shown: ONE PICTURE, GRID or LAYERS (see [Chord video](#chord-video)).
- The picture has the shape of the SIZE chosen for the export, so what you see is what the video file will look like. SIZE is one setting for all samplers, so every dock shows the same shape.
- ALL SAMPLERS / THIS ONE, at the top of the dock, chooses what the dock works on: every Bebo Sampler in the Live Set as one picture (the default), or this sampler alone. The choice covers the preview, the capture and the export, and is saved with the Live Set for each sampler.

### Stack

With several Bebo Samplers in a Live Set, their pictures are layers of one stack, one sampler per layer. Any of them can show the whole stack and export it. The STACK section sets this sampler's layer, and is saved with the Live Set.

- The readout says where the layer is, for example "BACK 1 OF 3" or "FRONT 3 OF 3". The up and down buttons move it one step toward the front or the back. A new sampler goes to the front.
- REVERSE turns the whole stack over: the front layer becomes the back one, and so on for all samplers.
- OPACITY: how much of the layer is seen, 0 to 100 %. Double-click for 100 %.
- MASTER: the opacity of the whole picture, all layers together, 0 to 100 %. Below 100 % the picture fades to black. Every sampler has a MASTER, and they multiply, so one of them at 0 % is enough for a black picture. Use one sampler's MASTER for a fade-out at the end of the song.
- OPACITY and MASTER are parameters of the plug-in (Video Opacity and Video Master Opacity), so Live can automate them. A capture writes down how they moved during the pass, and the export follows that. An opacity that did not move during the pass is exported as its slider stands when you click EXPORT MP4, so it can still be changed after the capture.
- BLEND: how the layer is mixed with what is behind it: Normal, Screen, Add, Multiply, Lighten, Darken or Difference.
- SILENT: what the layer shows while none of its notes is sounding.
  - Auto: the lowest layer keeps its last frame, and the layers above it are hidden, so each sampler's video appears with its notes and the one at the back fills the gaps. The box says which applies: "Auto (keep)" or "Auto (hide)".
  - Keep picture: the last frame stays.
  - Hide picture: the layer is shown only while a note sounds.
- With VIDEO TRACKS at 2 or more, a hidden layer hides each grid cell by itself: a cell is shown while its note sounds.
- When Live's transport stops, the picture stays as it was at that moment: a layer that was showing because its note sounded is not hidden, although Live ends the note. So you can stop the song at any point and move the pictures around (in the dock, or in the [Compositor](#compositor)). The layers are hidden again as usual when the song runs again. Notes played by hand while the song is stopped show and hide as usual.
- A video of another shape than the picture is fitted inside it. The area around it is see-through, not black.
- With THIS ONE chosen, the sampler is shown alone. Its own OPACITY and MASTER still apply to it, in the preview and in the export. BLEND, SILENT and the order have nothing to act on while it is alone, but they can still be set: they are the layer's settings in the stack, and they apply when ALL SAMPLERS is chosen here or in another sampler.
- The picture's size and frame rate are those of the lowest layer that has a video, unless SIZE and the frame rate of the EXPORT section say otherwise. With Source size, the picture changes shape when another video becomes the lowest layer. Choose a fixed SIZE to keep it the same.

### Layout

The LAYOUT section sets where this sampler's picture is in the frame. It applies to the preview and the export, with ALL SAMPLERS and with THIS ONE, and is saved with the Live Set.

- X and Y move the picture: how far its middle is from the middle of the frame, in percent of the frame's width and height (X 25 % is a quarter of the frame to the right, Y 25 % a quarter down). Parts outside the frame are cut off.
- SIZE makes it smaller or larger, 10 to 400 %.
- Drag a number left or right to change it (hold Shift for small steps), or turn the mouse wheel over it. Double-click puts it back.
- On the picture itself: drag to move this sampler's picture, turn the mouse wheel to size it, double-click to put it back. Near the middle and near 100 % it snaps. To place several samplers' pictures, use the [Compositor](#compositor).
- RESET puts X, Y and SIZE back.
- TURN is the sampler's NOTE TURN (the same setting as in the options, see [NOTE TURN](#note-turn)): Off, Flip, Right 90 or Left 90.
- ABOUT (with TURN at Flip) says what a flipped picture is mirrored about:
  - Own middle: the picture is mirrored where it is.
  - Frame middle: the picture is mirrored about the middle of the frame, so a picture that was moved to one side changes sides with every flip.
- GRID: how many notes of a chord get a picture of their own, and the columns and rows of the grid they are shown in (see [Chord video](#chord-video)). At Off, the picture is the newest note's, and the columns and rows are greyed out.

### Compositor

The compositor is one window for all Bebo Samplers of the Live Set. It shows the whole stack, and every sampler's picture can be placed in it without opening each sampler's own window. POP OUT in any dock opens it, with that dock's sampler picked. There is only one: POP OUT in another sampler brings the same window to the front and picks that sampler. The window stays above Live and can be resized.

- The picture on the left is the frame, always with all samplers. The picked sampler's picture has an outline with its file's name and four corner handles. The outline is dashed while that sampler shows nothing (between its notes, for example).
- Click a picture to pick its sampler. Where pictures overlap, the one in front is picked. Only the painted part of a sampler counts: the outline of a chord grid can be much larger than its pictures (a row of three cells leaves the area above and below them empty), and a click on such an empty part picks what is seen there, not the grid. Hold ALT to keep the picked sampler, anywhere inside its outline, for one that is behind another.
- Drag a picture to move it. Drag a corner handle to size it: the opposite corner stays where it is. The mouse wheel sizes the picked picture about its middle. Double-click a picture to put it back. Near the middle and near 100 % it snaps.
- LAYERS lists the samplers from the front to the back, each by its file's name, with its opacity. A filled dot means the sampler's picture is in the frame now. Click a row to pick that sampler (this is the way to pick one that shows nothing at the moment; once picked, it can be dragged inside its dashed outline). Drag a row up or down to change the order. REVERSE turns the stack over.
- LAYER holds the picked sampler's settings: the same OPACITY, BLEND, SILENT, X, Y, SIZE, TURN, ABOUT and GRID as in its dock (see [Stack](#stack) and [Layout](#layout)). A change here shows in the dock, and the other way round.
- FRAME holds what all samplers share: SIZE and the frame rate of the picture, and MASTER, the opacity of the whole picture. MASTER here shows all samplers' MASTER values multiplied. Moving it sets the back sampler's MASTER to that value and all others to 100 %.
- CAPTURE and EXPORT work as in a dock with ALL SAMPLERS chosen: every sampler is armed and captured together, and the export is the whole stack (see [Capture](#capture) and [Export](#export)). The sound choice and the folder start as they are in the dock the window was first opened from.
- The window closes with its close button, and when the last Bebo Sampler is removed. Closing it changes nothing: an export that is running goes on.

### Capture

A capture is one pass of the song. The plug-in writes down which frame every note showed (120 times a second), and keeps the sound the sampler made.

1. Click ARM CAPTURE (ARM ALL when there are several samplers). The button now says "ARMED: press play" (DISARM takes it back).
2. Play in Live. The capture starts with the transport and runs for as long as Live plays.
3. Stop Live (or click STOP in the dock). The dock shows the take and its length.

- Capturing needs a video file loaded in the sampler.
- With ALL SAMPLERS chosen, one click arms every Bebo Sampler in the Live Set, and one pass of the song gives each of them a take. It does not matter which sampler's window is used. Samplers with an audio file are captured too, for their sound.
- There is one take per sampler at a time: NEW CAPTURE replaces it (with ALL SAMPLERS, all of them). The take is not saved with the Live Set, so export it before closing Live.
- A very long capture can run out of room. The dock then says "The capture ran out of room and ends early", and the take holds the part before that.

### Export

EXPORT MP4 writes the take as an MP4 file (H.264 video and AAC audio). It can be clicked once there is a take. With ALL SAMPLERS chosen, it writes the takes of all samplers as one video, layered as in the preview, each at its own place in the song.

- SIZE: Source size (the size of the video file), 1920 x 1080, 1280 x 720, 1080 x 1920 (vertical) or 1080 x 1080 (square). A picture of another shape is fitted inside, with black around it.
- The box beside SIZE is the frame rate: Source fps (the frame rate of the video file), 24, 25, 30, 50 or 60.
- SIZE and the frame rate are the same for all samplers: a change in one sampler's dock changes them in every dock. They apply with ALL SAMPLERS and with THIS ONE, and are saved with the Live Set.
- AUDIO:
  - Sampler output: the sound the sampler made during the capture, as it left the plug-in (before the track's other devices). With ALL SAMPLERS, the sound of all of them, mixed.
  - Audio file...: any audio file, for example the whole song exported from Live. It starts where the capture started, so export the song from the same position.
  - None: a video without sound.
- CANCEL stops an export that is running.
- When the file is saved, SHOW IN FOLDER opens its folder, and the file can be dragged from the DRAG INTO LIVE strip onto a track in Live.

The export holds the pictures of the Bebo Samplers only. To add other pictures, combine the file with them in a video editor.

### Chord video

By default, the picture is the video of the newest note. To see every note of a chord, set the first GRID box of the dock's LAYOUT section to 2 tracks or more (up to 16). This is the VIDEO TRACKS setting of the panel's options: either one changes it. The setting is saved with the Live Set.

At 2 or more, the picture is a grid with one cell per video track.

- A note takes the first free cell when it starts and keeps it until it stops sounding.
- When all cells are taken, a note that has already been released gives its cell to the new note. If all notes are still held, the new note gets no video.
- A cell keeps its last frame after its note stops. Cells that have not been used yet are black.
- With the GRAIN engine and 2 or more video tracks, the cells are the grains instead, and their pictures are blended into one (the dock says LAYERS).
- The other two GRID boxes choose the columns and rows of the grid. They are greyed out until there are 2 video tracks or more, and while the dock says LAYERS. With both at Auto, the grid is as close to square as the video tracks allow (2 x 2 for 3 or 4 tracks, for example). Choose 3 columns and 1 row to put three notes side by side, or 1 column to stack them. If the columns and rows you chose have fewer cells than there are video tracks, rows are added so that no note is left out.
- X, Y and SIZE of the LAYOUT section move and size the whole grid.
- A capture keeps the grid or the layers, and the export shows them as the preview did.

### NOTE TURN

In the options, NOTE TURN makes each new note mirror its video (FLIP) or turn it 90 degrees (RIGHT, LEFT; cropped to fill the frame). The C command of the step table applies NOTE TURN to each note of the chord it cycles. The same setting is TURN in the dock's LAYOUT section, where ABOUT chooses whether a flipped picture is mirrored about its own middle or about the middle of the frame (see [Layout](#layout)).

## What is different from TOBO SAMPLER in REAPER

- No scripts are needed. Open Sample opens a file dialog by itself.
- The picture is in the plug-in (the VIDEO dock or its window), not in the host's video window, and there are no "TOBO video" tracks.
- A video is made with ARM CAPTURE and EXPORT MP4, not with a render script. It holds the samplers' videos only, not the rest of the project's.
- Each instance is a layer with its own place, opacity and blend, set in its STACK section, and its own position and size in the frame, set in its LAYOUT section or in the compositor window. In REAPER, the instances share one video window and the tracks' order decides.
- The look: a dark theme with coloured labels, and a logo of its own. A click on the logo opens an About card that credits TOBO SAMPLER and OtoSampler and links to them.
- Settings do not move between the two: a REAPER project's TOBO SAMPLER settings cannot be loaded in Live, or the other way round.
- Slice mode (the SLICE tab of the waveform) is new here: TOBO SAMPLER 0.1.2 does not have it.

## Troubleshooting

- **Bebo Sampler is not in Live's browser:** in Preferences > Plug-Ins, turn on "Use VST3 Plug-In System Folders" and click Rescan. Check that `C:\Program Files\Common Files\VST3\Bebo Sampler.vst3` exists.
- **`install.cmd` says the copy failed:** Live has the plug-in open. Close Live and run it again.
- **Bending one note of an MPE controller or clip does nothing:** MPE Mode is off for the device. Choose Enable MPE Mode in the menu of its title bar (see [MPE](#mpe)).
- **"COULD NOT READ THE FILE":** the file was moved or deleted, or FFmpeg cannot open it.
- **The dock says "Load a video file in the sampler to see it here" or "Sound only: no picture to show":** the loaded sample is an audio file. The sampler still plays it.
- **ARM CAPTURE says "Capturing needs a video file loaded in the sampler":** load a video file first.
- **EXPORT MP4 cannot be clicked:** there is no take yet ("Capture a take first"). Arm, play in Live, and stop.
- **A sampler's picture disappears between its notes:** it is not the lowest layer of the stack, and its SILENT is Auto. Set SILENT to Keep picture, or choose THIS ONE to see it alone. To place it, stop Live while it shows (the picture then stays), or pick it in the compositor's LAYERS list.
- **The button stays on DISARM after a capture:** one of the samplers did not see Live play (its device or track is off, for example). Click DISARM; the takes of the others are kept.
- **The exported video's sound is only the sampler:** that is "Sampler output". Export the song from Live as an audio file and choose it with AUDIO > Audio file...
- **The picture stutters with VIDEO TRACKS above 1:** use fewer video tracks, or a smaller copy of the video file. The export is not affected: it reads every frame it needs.

## What is in this repository

- `vst3/`: the plug-in.
  - `src/engine`: runs `ToboSampler.jsfx` (with [ysfx](https://github.com/JoepVanlier/ysfx)) and decodes sample files.
  - `src/plugin`: the VST3, its window, the panel, the VIDEO dock and the compositor window.
  - `src/video`: the preview, the capture and the export.
  - `tools/make_theme.py`: makes the dark theme from the original's panel during the build.
  - `tests/`: test programs. `tobo_plugintest` runs the plug-in with a media file, clicks through its window and writes pictures and exported videos; `tobo_viewtest` checks the sample view's zoom and flags, and the slices (see [vst3/README.md](vst3/README.md)).
  - `fetch_deps.cmd`, `build.cmd`, `install.cmd`: the scripts under [Installation](#installation).
  - `THIRD_PARTY.md`: the libraries in the plug-in and their licences.
- `ToboSampler.jsfx`, `gfx/`: the original plug-in and its pictures. Bebo Sampler runs this file and makes its theme from these pictures.
- `ToboSampler_video_sync.lua`, `ToboSampler_render_video.lua`, `ToboSampler_sync_at_startup.lua`, `tools/`: the original's scripts for REAPER and for its releases. Bebo Sampler does not use them.
- `README_ja.md`: the original's readme, in Japanese.
- `docs/`: the pictures in the readmes.
- `TODO.md`: what is planned and not built yet.

## Credits

- TOBO SAMPLER: Tobokegao (AGPL-3.0)
- OtoSampler: tempma1n (AGPL-3.0)
- Filter models: ported from Saike's FM Filter 2 and protosynth ([JoepVanlier/JSFX](https://github.com/JoepVanlier/JSFX)), under the license in [LICENSE_Saike_filters.txt](LICENSE_Saike_filters.txt)
- In the plug-in: ysfx (with WDL, EEL2 and LICE), JUCE 8, the VST3 SDK, FFmpeg 8 with libx264, and stb. See [vst3/THIRD_PARTY.md](vst3/THIRD_PARTY.md).
- The Bebo logo is drawn by `vst3/tools/make_theme.py`. It does not use the lettering of the original's logo (outlines of QuickExpress by Gray Graphics).

## Acknowledgements

From the original: the envelope curves, LFOs, unison, arpeggiator and granular controls are inspired by Serum 2. The ARP TABLE (the step table) is inspired by the tables of Little Sound Dj (LSDj). The sampler contains no code, presets, samples or graphics from either.

## Trademarks

VST is a registered trademark of Steinberg Media Technologies GmbH. Ableton and Live are trademarks of Ableton AG. REAPER is a trademark of Cockos Incorporated. Serum and Serum 2 are products of Xfer Records. Little Sound Dj (LSDj) is software by Johan Kotlinski. Game Boy is a trademark of Nintendo. All other product names are the property of their respective owners. Bebo Sampler is an independent project and is not affiliated with, endorsed by, or sponsored by Steinberg, Ableton, Cockos, Xfer Records, Johan Kotlinski or Nintendo.

## License

[GNU Affero General Public License v3.0](LICENSE), the same as the original.
OtoSampler was modified into TOBO SAMPLER by Tobokegao from November to December 2026.
TOBO SAMPLER was ported to VST3 as Bebo Sampler in December 2026.
