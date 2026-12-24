# To do

What is planned and not built yet.

## Slice mode: strum keys

Slice mode (the SLICE tab of the waveform) plays every slice at the sample's own pitch. To change the pitch, PITCH is
turned or automated; that moves all slices together.

The plan, in Ben's words (2026-12-24): "add sort of like a strum mode, where two octaves above middle C you can press a
note and it'll play it at that note."

So: the keys from two octaves above middle C (MIDI note 84) upward play a slice at the pitch of the key pressed, and no
automation is needed to play a slice as a melody.

Not decided yet (to settle with Ben before building, as it changes what the keys do):

- Which slice these keys play: the one played last from the slice keys, or one chosen in another way.
- Which key gives the sample's own pitch: note 84, or ROOT KEY.
- What happens with more than 24 slices. The slice keys start at middle C (note 60), so slice 25 is on note 84 already,
  where the strum keys are meant to start.
- Whether a strum key cuts its slice at the next marker, as a slice key does.

In the code: `slice_pick` in `ToboSampler.jsfx` says which slice a key plays (`SL_KEY0` is slice 1's key), and the
voice's field `F_SLC` takes the key out of the pitch. A comment there points back to this file.
