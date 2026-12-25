# Basset: audio

Basset plays sounds and music, in groups whose volume the player can change, and louder when they are near. It uses SDL_mixer.

## What is in it

| Header | Contents |
|---|---|
| `audio_source.h`, `audio_listener.h` | The components `AudioSource`, which plays a sound, and `AudioListener`, which hears it |
| `audio_service.h` | `Audio` in Lua: single sounds, music with fading, and volumes |
| `audio_clip.h` | `AudioClip`, a WAV or Ogg Vorbis file |
| `audio_settings.h`, `distance.h` | The groups of a project, and how sounds get quieter with distance |
| `clip_player.h` | Plays a sound without a game, for the preview in the editor |

## How to use it

In Lua:

```lua
Audio.playMusic(self.song, { fade = 1.0 })
Audio.setVolume("music", 0.5)
```

Without a sound device, as in tests and on servers, everything still takes the time that it would take.

## More

- [Specification](../../docs/specs/basset.md): all details, and the reasons behind them
- [Audio](https://thfona.github.io/mutt-engine/manual/audio/), in the wiki
