# Basset: Audio

| | |
|---|---|
| Target | `mutt_basset` |
| First needed | M2 |
| Depends on | Basenji, Beagle, Newfoundland, Collie, Labrador, Corgi |
| Third-party | SDL_mixer 3 (private) |

Basset plays sound effects and music.

## 1. Audio files

Basset loads WAV and Ogg Vorbis (DEC-049). SDL_mixer is built with its own WAV reader and `stb_vorbis`, and every other format is switched off, so no extra libraries ship with a game.

| Import setting | Default | Meaning |
|---|---|---|
| `mode` | `auto` | `decoded`, `streamed`, or `auto`, which streams anything longer than 10 seconds |
| `loopStart` | `0` | Seconds. A looping sound returns here, so a track can have an introduction |

- **Decoded** sounds are unpacked when loaded. They start quickly and use little processing time.
- **Streamed** sounds stay compressed in memory and are unpacked while playing. A ten-minute track at 160 kbit/s takes about 12 MB instead of about 200 MB.

SDL_mixer loads audio from any thread, so decoding happens in the background like other assets.

## 2. Playing sounds

### 2.1 AudioSource

| Property | Default | Meaning |
|---|---|---|
| `clip` | None | Audio asset |
| `group` | `"effects"` | [Group](#3-groups) that controls its volume |
| `volume` | `1` | 0 to 1 |
| `pitch` | `1` | 0.25 to 4. Also changes the speed |
| `loop` | `false` | Repeat until stopped |
| `playOnStart` | `false` | Start in OnStart |
| `priority` | `0` | Higher values are kept when too many sounds play |

| Lua | Effect |
|---|---|
| `source:play(options)` | Starts from the beginning, or restarts. `{ fade = 0.5 }` fades in |
| `source:pause()`, `source:resume()` | Resume continues from the same position |
| `source:stop(options)` | Stops, optionally fading out |
| `source:fadeTo(volume, seconds)` | Changes the volume gradually |
| `source:isPlaying()` | False when stopped, paused, or finished |
| `source.time` | Position in seconds. Can be changed |

A source plays one sound at a time. Disabling or destroying it stops the sound. When a sound ends by itself, the object receives `SoundFinished { source, clip }`.

### 2.2 Audio service

| Lua | Effect |
|---|---|
| `Audio.playOnce(clip, options)` | Plays a sound that no object owns, so destroying a coin does not cut off its sound. Options are `volume`, `pitch`, `group`, and `priority` |
| `Audio.playMusic(clip, options)` | Plays music, crossfading from the current track over `fade` seconds, 1 by default. Does nothing if the clip is already playing |
| `Audio.stopMusic(options)` | Fades out the music |
| `Audio.volume(group)`, `Audio.setVolume(group, volume)` | Group volume. `"master"` affects everything |

Music belongs to the world, not to a scene, so it keeps playing during a scene change. It loops unless `loop = false` is given.

## 3. Groups

Groups are defined in the `audio` section of the project file:

```json
{
  "voices": 64,
  "groups": {
    "music":   { "volume": 0.8, "playsWhilePaused": true },
    "effects": { "volume": 1.0 },
    "ui":      { "volume": 1.0, "playsWhilePaused": true }
  }
}
```

These three groups exist by default. A project can change them and add others. An unknown group name is an error.

A sound's final volume is source × group × master. SDL_mixer has no group volume of its own, so Basset calculates the result and sends it to each track when any part changes.

Group volumes changed by the player are not saved automatically. The game stores them with its own [settings](labrador.md#44-m2-save-data).

## 4. Pausing

| Situation | Effect |
|---|---|
| Game pause | Sounds pause, except in groups with `playsWhilePaused` and on objects marked `runWhilePaused` (DEC-050) |
| Editor suspend | Everything pauses |
| Window loses focus | No effect by default. With `"muteWhenUnfocused": true` in the `audio` section, all sound is silent until focus returns |
| `timeScale` changes | No effect. Scripts can change `pitch` for slow motion |

## 5. Inside

- Each playing sound is one SDL_mixer track. Tracks are created once, up to `voices`, and reused.
- When all are busy, the sound with the lowest priority is replaced, and among equals the quietest. If the new sound has a lower priority than every playing one, it is not played.
- Music uses two tracks of its own, which are never taken for other sounds.
- Mixing runs on SDL's audio thread. Fades that start or stop a sound are done by SDL_mixer. `fadeTo` and group changes are applied once per frame.
- SDL_mixer reports a finished track from the audio thread. Basset only adds it to a queue there, and sends the event in step 1 of the next frame.
- With no audio device, the game runs silently and logs a warning. Sounds still advance and finish, so scripts that wait for them continue.
- When the default device changes, for example when headphones are connected, sound follows it.

Headless runs use a mixer with no device, which tests advance by exact amounts. They can then check the mixed samples directly.

## 6. Later milestones

- **Positional audio (M3).** An `AudioListener` component, with volume and panning based on distance.
- **Later.** Effects such as echo and low-pass filters.

## 7. Tests

- Play, pause, resume, and stop work, and resume continues from the paused position.
- 32 sources mix without gaps. When every voice is busy, new sounds follow the priority rules.
- A looping sound has no gap or click at the join, with and without `loopStart`.
- Changing one source, one group, or the master volume affects only what it should.
- A crossfade never falls silent and ends with only the new track playing.
- A ten-minute track uses less than 20 MB.
- A game pause stops effects and leaves music playing. Destroying a source stops its sound, but not one started with `playOnce`.
- By hand on each platform: sound is audible, and switching devices works.

## 8. Requirements owned

| Requirement | Where |
|---|---|
| TEC-009 | Introduction, §1 |
| AUD-001 | §2 |
| AUD-002 | §5 |
| AUD-003 | §2.1 |
| AUD-004 | §1, §2.1 |
| AUD-005 | §2.1 |
| AUD-006 | §3 |
| AUD-007 | §2 |
| AUD-008 | §6 |
| AUD-009 | §1 |
