# OBS Music Visualizer

An OBS Studio plugin that:

- **Captures music metadata** (track title, artist, album, album art) from any
  app that uses the Windows SMTC (System Media Control) contract:
  - Spotify
  - Apple Music
  - Amazon Music
  - Windows Media Player
  - Browsers streaming music, and anything else exposing transport controls

- **Visualizes audio in real time** with a dependency-free FFT:
  - Frequency bars (log-ish grouping, configurable bar count)
  - Optional waveform mode
  - Attach it as a filter to *any* audio source (desktop audio, app audio, etc.)

## Building

### Prerequisites

- Windows 10/11 SDK with C++ workload
- CMake 3.16+
- [obs-studio](https://github.com/obsproject/obs-studio) source (for headers)
  or the OBS `obs.dll` import library + headers
- Visual Studio 2022 (MSVC) recommended

### Build steps

```powershell
cmake -B build -G "Visual Studio 17 2022" -A x64 `
  -DLIBOBS_API_DIR="C:/path/to/obs-studio/libobs"
cmake --build build --config Release
```

Install the resulting `obs-music-visualizer.dll` into:

```
%APPDATA%\obs-studio\plugins\64bit\obs-music-visualizer\
```

along with the `locale/` folder.

## Usage

1. **Now Playing overlay**: Add the *Music Now Playing* source to your scene.
   It shows the current track/artist/album whenever any supported player is
   playing.
2. **Audio visualization**: Add the *Audio Visualizer (Music)* filter to any
   audio source (e.g. Desktop Audio capture) and configure bar count, colors,
   smoothing, etc.

## How metadata capture works

All four target players (Spotify, Apple Music, Amazon Music, Windows Media
Player) expose playback info through the Windows SMTC API
(`Windows.Media.Control.GlobalSystemMediaTransportControlsSessionManager`).
The plugin polls session state at 2 Hz and publishes the highest-priority
active session (Spotify > Apple Music > Amazon Music > Windows Media Player)
into a thread-safe snapshot that OBS sources read.

## License

MIT
