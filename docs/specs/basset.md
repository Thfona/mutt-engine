# Basset: Audio

| | |
|---|---|
| Target | `mutt_basset` |
| First needed | M2 |
| Depends on | Basenji, Beagle, Newfoundland, Collie, Labrador, Corgi |
| Third-party | SDL_mixer 3 and SDL3 (private) |

Basset plays sound effects and music.

## 1. Audio files

Basset loads WAV and Ogg Vorbis (DEC-049). SDL_mixer is built with its own WAV reader and `stb_vorbis`, and every other format is switched off, so no extra libraries ship with a game. The asset type is called `AudioClip`.

| Import setting | Default | Meaning |
|---|---|---|
| `mode` | `auto` | `decoded`, `streamed`, or `auto`, which streams anything longer than 10 seconds |
| `loopStart` | `0` | Seconds. A looping sound returns here, so a track can have an introduction |

Only these settings decide how a sound loops. Loops that a program for composers has written into a file, such as the `LOOPSTART` comment of an Ogg file, are ignored.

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

- `play` is an error on a disabled source, without a clip, or with an unknown group. A clip whose file is missing or broken is silent, because the problem was logged when it was loaded.
- Changes of `volume`, `pitch`, `loop`, `group`, and `priority` are heard from the end of the frame. A new `clip` is used by the next `play`.
- Setting `volume` ends a `fadeTo`. The time of a fade stands still while the sound is paused by the game.
- Without a sound, `time` is 0, and changing it has no effect.

### 2.2 Audio service

| Lua | Effect |
|---|---|
| `Audio.playOnce(clip, options)` | Plays a sound that no object owns, so destroying a coin does not cut off its sound. Options are `volume`, `pitch`, `group`, and `priority` |
| `Audio.playMusic(clip, options)` | Plays music, crossfading from the current track over `fade` seconds, 1 by default. Without other music, it starts at once unless `fade` is given. Does nothing if the clip is already playing |
| `Audio.stopMusic(options)` | Fades out the music, over `fade` seconds, 1 by default |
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

These three groups exist by default. A project can change them and add others, but not one called `master`. `voices` is from 1 to 256. An unknown group name is an error when a sound plays. An unknown entry of the settings is ignored with a warning, and an invalid value is an error.

A sound's final volume is source × group × master. SDL_mixer has no group volume of its own, so Basset calculates source × group and sends it to each track when either part changes. The master volume is that of the whole mixer.

Group volumes changed by the player are not saved automatically. The game stores them with its own [settings](labrador.md#44-m2-save-data).

## 4. Pausing

| Situation | Effect |
|---|---|
| Game pause | Sounds pause, except in groups with `playsWhilePaused` and on objects marked `runWhilePaused` (DEC-050) |
| Editor suspend | Everything pauses, because the device does. `World::setSuspended` tells the systems of a world |
| Window loses focus | No effect by default. With `"muteWhenUnfocused": true` in the `audio` section, all sound is silent until focus returns |
| `timeScale` changes | No effect. Scripts can change `pitch` for slow motion |

## 5. Inside

- Each world in play mode has its own mixer, so every sound ends with its world. A world in edit mode has none.
- Each playing sound is one SDL_mixer track. Tracks are created once, up to `voices`, and reused.
- When all are busy, the sound with the lowest priority is replaced, and among equals the quietest, without a `SoundFinished` event. If the new sound has a lower priority than every playing one, it is not played.
- Music uses two tracks of its own, which are never taken for other sounds.
- `ClipPlayer` plays one sound without a world. The editor uses it.
- Mixing runs on SDL's audio thread. Fades that start or stop a sound are done by SDL_mixer. `fadeTo` and group changes are applied once per frame.
- In step 1 of each frame, Basset looks for tracks that have ended, and sends their events. Nothing of the engine runs on the audio thread.
- `Platform::hasSound` decides whether there is a device to open. With no audio device, the game runs silently and logs a warning. Sounds still advance and finish, so scripts that wait for them continue.
- When the default device changes, for example when headphones are connected, sound follows it.

Headless runs use a mixer with no device, which advances by the time of each frame. Tests can then check the mixed samples directly, with `AudioService::mixed`.

## 6. Later milestones

### 6.1 M3: Positional audio

`AudioListener` marks the object that hears, such as the player. It has no properties. With several, the most recently enabled one is used. Without one, the camera in use hears, so most games need none. The engine tells Basset where the camera is, because Basset does not depend on Dalmatian. Without a camera as well, positional sounds are heard like the others.

| New `AudioSource` property | Default | Meaning |
|---|---|---|
| `positional` | `false` | Volume and side depend on the place of the object |
| `minDistance` | `2` | World units. Full volume up to here |
| `maxDistance` | `20` | Silent from here on |
| `falloff` | `linear` | `linear`, or `smooth`, which drops quickly at first |
| `panStrength` | `1` | 0 keeps the sound in the middle |

- `Audio.playOnce` takes `position`, and the same settings, as options.
- For the distance `d`, `t` goes from 0 at `minDistance` to 1 at `maxDistance`. The volume is `1 - t`, or `(1 - t)²` for `smooth`.
- The side depends on how far the source is to the left or right of the listener as the camera shows it, so a turned camera turns the sound as well. It is fully on one side at `maxDistance`, with equal loudness on the way. A sound in the middle that is close is as loud as one that is not positional.
- Basset calculates the volume of the left and right side itself and sends them to SDL_mixer. Its own 3D positions would use a curve that cannot be set. A positional sound uses the two front speakers only, and comes from one point, so the sides of a stereo file are combined.
- Volume and side change once per frame, with a ramp of 10 milliseconds, so fast movement does not click.
- A sound that is out of reach goes on silently, so that it is at the right place when it can be heard again. It is the first one to be replaced when all voices are busy, whatever its priority. It never takes the voice of a sound that is heard.
- If `maxDistance` is not greater than `minDistance`, the Inspector shows a warning. The sound then stops abruptly at `maxDistance`.
- There is no Doppler effect, and walls do not dampen sounds.

## 7. Tests

- Play, pause, resume, and stop work, and resume continues from the paused position.
- 32 sources mix without gaps. When every voice is busy, new sounds follow the priority rules.
- A looping sound has no gap or click at the join, with and without `loopStart`.
- Changing one source, one group, or the master volume affects only what it should.
- A crossfade never falls silent and ends with only the new track playing.
- A ten-minute track uses less than 20 MB.
- A game pause stops effects and leaves music playing. Destroying a source stops its sound, but not one started with `playOnce`.
- In M3: the mixed samples of a source that passes the listener rise and fall as calculated, and move from one side to the other. With a turned camera, the sides change.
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
| AUD-008 | §6.1 |
| AUD-009 | §1 |
