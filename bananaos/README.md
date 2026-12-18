# CMP Universal for BananaOS

An English-language music and video player for RG DS and RG DS Plus, built with C++20, SDL2 and libmpv. The top screen shows media and artwork. The lower screen holds the controls. Opening **Apps → CMP** shows separate video and music resume cards without starting playback.

[Pulse](docs/brand.png) · [Home](docs/home.png) · [Video controls](docs/remote.png) · [Albums](docs/flow.png) · [Track list](docs/songs.png) · [Settings](docs/settings.png)

## Installation

In BananaOS Store, select **CMP** and choose Install when it appears in the official catalog. Open **Apps → CMP**. The package is built for ARM64. Allow about 300 MiB on the data card, plus room for the download and cache. RG DS Plus was tested on BananaOS 0.8.0. RG DS screen size was tested with a dummy display. High-resolution video can drop frames with software decoding.

For manual installation, use the manual bundle with a top-level `store` folder and merge it into the existing folder on the card. Preserve other apps. The `CMP-BananaOS-<version>-aarch64.zip` release asset is an input to the Store installer, with a single `cmp` folder. The Store creates its own launcher.

- The launcher lives at `/data/store/tiles/CMP.sh` and the program at `/data/store/apps/cmp`.
- Videos are scanned under `/data/Videos` and `/data/roms/mplayer`. Use folders for shows and seasons.
- Music is scanned under `/data/Music` and `/data/roms/music`. Use Artist/Album or Artist - Album folders. Choose Refresh on the home screen after adding files.
- Original filenames, lyrics, embedded titles and media languages are preserved. Playback positions, preferences and logs live under `/data/home/.config/cmp-native`.

## Controls

| Control | Action |
|---|---|
| D-pad | Move focus between buttons and list items. Moving focus leaves playback unchanged. |
| A | Activate the highlighted button or list item. The player starts with focus on Play / Pause. |
| B | Go back. On the home screen, confirm or cancel exit. |
| Start | Play or pause independently of focus. |
| Select | Open or close Settings. |
| L1 / R1 | Double press within 2.5 seconds to switch episodes. Change music tracks, preview albums or switch settings tabs. |
| L2 / R2 | Page through lists. Jump between chapters, or seek 60 seconds in videos without chapters. Seek 10 seconds in music. |
| X / Y | Cycle subtitles or audio in video. Show lyrics or albums in music. |
| Right stick | In video, move left for subtitles, right for audio, up for chapters or down for the library. |
| Left stick | Seek 30 seconds horizontally or five minutes vertically. |
| L3 / R3 | Change speed or toggle subtitle visibility on supported controllers. |

**Screen off** powers down the bottom backlight through the BananaOS mapping in `/run/banana/backlight-bottom`. Touching the lower panel wakes it immediately. The entire first gesture is consumed so the tap cannot trigger playback controls. Choose **Always on** to disable the 10-second automatic timeout during playback. Manual screen-off still works. The app restores the backlight on normal exit. The lower touch bus defaults to `fe5e0000.i2c` and can be set with `BANANA_TOUCH`.

**Video** supports audio and subtitle lists, subtitle style and delay, and per-file resume. The initial preferences are Japanese audio and Turkish subtitles. Saved selections take precedence. Skip intro uses a chapter marker when available, otherwise the button reads +85s. Undo is available for 5.5 seconds. Pressing B pauses the video and saves its position. Files saved in the first two seconds or last 5% restart from the beginning.

**Music** keeps playing while browsing. Press X from Albums to browse artists. Swipe horizontally or press L1 / R1 to preview albums. Choose Play album or select a track. Artwork comes from a cover file such as cover.jpg or cover.png, then the first track's embedded image. Albums without art get a colored record. Timed lyrics use a matching .lrc file.

## Development

```sh
./dev make -B -j4 test
./dev sh tests/package.sh
./dev sh packaging/pack.sh
./dev python3 packaging/store.py
```

Run these commands in the `bananaos` directory on a Docker host with ARM64 support. The manual bundle is written to `build/universal/store`. The Store ZIP and its SHA-256 checksum are written to `build`. Regenerate the app artwork from the outlined Pulse SVGs with `sh branding/render.sh` and librsvg. Dependencies include SDL2, SDL2_image, SDL2_ttf, libmpv, libavformat and libavutil. Run `build/cmp --library /video /music` to open the home screen. Direct file playback, `--music` and `--video` are supported.

Default tests use dummy displays, silent audio and temporary files for backlight controls. The separate on-device panel test uses `CMP_TEST_BACKLIGHT=1 CMP_TEST_PANEL_ONLY=1` with the ARM64 test executable and a placeholder positional argument. It briefly switches the lower backlight off and on, injects an SDL finger event and checks both power nodes. Physical touch calibration requires a manual test.

## Source and licenses

Based on [CMP 0.6.2](https://github.com/cobanov/cmp/tree/v0.6.2). CMP is GPL-2.0-or-later. See LICENSE. The Inter font ships with its OFL license. The custom Pulse mark is provided with this distribution.

The release tag prefix is `banana-v`. Each release provides the Store ZIP, checksums and a link to the matching library source archive. Releases with identical libraries share the same archive. The archive holds the Debian source packages, including upstream tarballs and Debian patches. Match each shared object to its source version via `licenses/sources.tsv` in the app or `versions.tsv` in the archive. Use `dpkg-source -x <package>.dsc` to unpack one. Source URLs and SHA-256 hashes are in `source-urls`. The zipped player uses the device's SDL2 display backend and sound drivers. Full package notices are under `licenses/`.
