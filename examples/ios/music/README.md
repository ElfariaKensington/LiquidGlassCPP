# Music Demo

An offline Apple Music interface study built with the portable C++20 LiquidGlassCPP controls. It uses the shared Metal renderer on Apple platforms. The four tabs, search field, menu buttons and mini player use the library's retained controls. Artwork scrolls on the backdrop beneath the glass.

## Try it

* Swipe a Home shelf sideways, or scroll down to collapse the player into the tab bar. On desktop, drag or use the trackpad.
* Tap a Home station to see sample albums. Open an album and select a track to see the on-demand player. Search filters the bundled albums, artists and song titles. Try Search → Charts → song ellipsis → Go to Artist. Press and hold the featured release to lift its preview. Tap the preview to open the album.
* The demo starts with a paused radio station. Tap the mini player to see the LIVE layout, then use the ellipsis and Go to Album. The Library starts empty, as on the reference device.
* Tap the mini player or drag it up to see Now Playing. Try the transport controls, scrubber, volume slider and queue. Drag down to dismiss. Escape also works on desktop.
* Drag from the leading edge of a detail page to return. Reverse the drag and release near the edge to stay on that page.
* Open Radio’s station and genre directories. In Library, try Edit, the four collections and the Playlists filter and view menus.
* The demo follows light and dark system appearance.

All playback states are simulated. No audio, network requests, account access or changes to a music library occur. Artist, playlist and radio views use sample content. The profile, device name, subscription offers, lyrics, AirPlay and library actions are visual placeholders. Promotional panels are static samples. The catalog, sample picks and artwork are static. See [the credits](CREDITS.md).

## Build

From the repository root on macOS, configure and launch the desktop preview.

```sh
cmake -S . -B build-music -DCMAKE_BUILD_TYPE=Release -DLG_BUILD_IOS_EXAMPLE=ON
cmake --build build-music --target MusicDemo --parallel
open build-music/MusicDemo.app
```

For a reproducible tour of the app, run the built-in capture checks. They exercise tab and album navigation, menus, shelf gestures, cancellation, minimization, search results, player controls, different viewport sizes and a right-to-left tab layout. Captures are rendered by Metal without a system status bar.

```sh
build-music/MusicDemo.app/Contents/MacOS/MusicDemo --capture build-music/previews
```

The desktop build also exports six motion replays. Each produces numbered PNGs at 30 fps. The additional gesture sequences exercise cancelled input, edge navigation, rapid tab changes, search reversal, interactive player presentation, both queue layouts and a 320-point mirrored window. The drag replay checks label positions, both scale axes, clips, selection masks, artwork, glass dispersion and steady input rectangles against the renderer’s draw commands. It includes diagonal reversals, cancellation and release in both bar layouts. The reselect replay holds and releases Home twice to check that the page stays at full opacity.

```sh
app=build-music/MusicDemo.app/Contents/MacOS/MusicDemo
"$app" --motion build-music/tour
"$app" --navigation build-music/navigation
"$app" --player build-music/player
"$app" --compact build-music/compact
"$app" --drag build-music/drag
"$app" --reselect build-music/reselect
```

Use `--check-navigation`, `--check-player`, `--check-compact`, `--check-drag` or `--check-reselect` with the same folder arguments to run those checks without saving frames. The library’s `ios_bars` test also checks for overlap and first-frame jumps at 120 Hz in both layout directions.

For iPhone and iPad, follow the toolchain setup in [IOS.md](../../../IOS.md) and build the MusicDemo scheme. The project packages the shader and artwork into the app.

```sh
cmake -S . -B build-ios -G Xcode -DCMAKE_SYSTEM_NAME=iOS -DCMAKE_OSX_DEPLOYMENT_TARGET=27.0 -DLG_BUILD_IOS_EXAMPLE=ON
cmake --build build-ios --config Release --target MusicDemo -- -sdk iphonesimulator
```

## Reference

The four tabs, Radio directories, collection views, focused Search, Charts, artist and album detail, press preview, LIVE player, queue, menus and compact navigation were compared directly with Apple Music on a mirrored iPhone. Paired frames informed the animation endpoints and some intermediate states. Exact timing and unobserved interactions are approximations. Sample music, profile, device name and promotional artwork may differ. Additional references include the iPhone User Guide sections on [discovering music](https://support.apple.com/en-us/guide/iphone/iph850be8527/ios) and [the player](https://support.apple.com/en-us/guide/iphone/iph676daac9b/27/ios/27). This independent demo uses sample screens and does not implement Apple's services.
