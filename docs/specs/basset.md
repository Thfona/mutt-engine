# Basset: Audio

| | |
|---|---|
| Target | `mutt_basset` |
| First needed | M2 |
| Depends on | Basenji, Beagle, Newfoundland, Collie, Labrador, Corgi |
| Third-party | SDL_mixer 3 (private) |

Basset plays sound effects and music. **Status: direction only**, to be detailed before M2.

## 1. Design

- The `AudioSource` component has a clip, volume, pitch, looping, a group, and `playOnStart`. It supports play, pause, resume, stop, and fades.
- `Audio.playOnce(clip)` plays a sound that needs no object, so it is not cut off when its source is destroyed.
- Each playing sound is an SDL_mixer track. When all tracks are in use, the quietest sound with the lowest priority is stopped.
- Groups such as `music` and `effects` are listed in the project file, each with its own volume. A sound's final volume is source × group × master.
- Short sounds are decoded into memory. Long ones are streamed, chosen per asset in its import settings.
- Mixing runs on SDL's audio thread. Game code only sends it commands, and "sound finished" events are delivered in step 1 of the next frame.
- With no audio device, the game runs silently and logs a warning.

M3 adds an `AudioListener` component, with volume and panning based on distance.

## 2. To settle before M2

- Supported file formats. WAV and Ogg Vorbis are the suggested minimum.
- Whether a game pause also pauses audio, and how music opts out.

## 3. Requirements owned

| Requirement | Where |
|---|---|
| TEC-009 | Introduction |
| AUD-001 | §1 |
| AUD-002 | §1 |
| AUD-003 | §1 |
| AUD-004 | §1 |
| AUD-005 | §1 |
| AUD-006 | §1 |
| AUD-007 | §1 |
| AUD-008 | §1 |
| AUD-009 | §1 |
