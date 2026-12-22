# FH Viewer

Waveform viewer and audio-reactive music visualizer with MP4 export, VST3 for Windows (Faderhaus FH series, Pro line).
The audio passes through unchanged (bit-exact, zero latency); the plugin only listens.

[![ko-fi](https://ko-fi.com/img/githubbutton_sm.svg)](https://ko-fi.com/Z6C22C3YPM)

The interface looks like the Faderhaus app rather than an effect plugin: a sidebar with the areas Waveform, Video,
Export and Settings, flat cards, sliders and switches instead of knobs, and tile grids for looks, visuals, backgrounds
and fonts. The window resizes freely; light and dark follow Windows (or the choice under Settings).

## View

- **Live waveform**, scrolling from right to left (window 2 / 5 / 10 / 20 s), coloured by loudness.
- **Recording**: REC records the incoming audio now, ARM records while the host plays (starts with playback, stops when
  it stops), up to 5 minutes. Mouse wheel zooms around the mouse, drag scrolls, Shift-drag selects a section,
  double-click shows everything, the overview strip below moves the visible window. An audio file can be dropped in.
- **True waveform**: a min/max contour per pixel; zoomed in far enough it becomes the sample curve with a dot per
  sample. An optional faint RMS core sits inside the contour.
- **Colour by loudness**: each column takes the colour of its RMS level within the range (default −42 dB … 0 dB).
  Presets Faderhaus (the FH Mixer waveform colours), Heat, Ocean, Neon, Accent, or three custom colours
  (quiet / mid / loud). "Amplitude" colours vertically instead (quiet in the middle, loud at the edges).

## Video

A 16:9 canvas shows the scene, rendered with OpenGL on its own thread (offscreen context, 4x MSAA). Double-click the
canvas for a large view. Drop an image (background) or an audio file (becomes the recording) onto the window.

- **Visual**: particles lying on a plate like rice on a speaker (every drum stroke throws them in the same frame,
  gravity pulls them back, they bounce, scatter and gather on nodal lines; highs make them jitter; amount, jump,
  gravity), particle cloud, spectrum bars (with peaks and reflection), spectrum ring, tunnel (fragment shader), 3D
  terrain built from the spectrum history with a striped sun (drum strokes send a jagged ridge through it; hardness
  sets how sharp it is, quiet music stays smooth), Oscilloscope and FH Visuals (see below). Intensity, speed, density; colours come from
  the same loudness gradient as the View.
- **Oscilloscope**: shows the beam of a running FH Oscilloscope instance (chosen by name) with a phosphor look. The
  beam is recorded in step with the audio and redrawn frame by frame in the video. Without an instance the stereo
  signal is drawn as X/Y.
- **FH Visuals**: a scene of the FH Visuals engine (eleven scenes, e.g. Ink Storm, Deep Fold, Sand Choir) fills the
  picture in the preview and in the video; waveform, shapes and text stay on top. The engine lives in the
  neighbouring repository (`../FH Visuals/Engine`, CMake option `FHVIS_ENGINE_PATH`); without it the plugin builds
  and this visual stays empty.
- **Backgrounds**: a gallery of eight built-in pictures (drawn in code, 1920 x 1080) with thumbnails, or your own
  image.
- **Layers** (each on/off, settings below the canvas): background image (dim, motion) or a dark gradient, visual,
  shapes (kick shapes from the low band: ring / hexagon / triangle / square; sparkles from the high band), waveform
  (scrolling, or whole track with playhead; bottom / centre / top; the size scales around its centre), title and
  artist (position, size, colour, font, weight, tracking, shadow or glow).
- **Fonts**: embedded Source Sans 3, Manrope, Montserrat, Bebas Neue, Playfair Display, Space Grotesk, Oswald (all
  SIL OFL 1.1, licence texts in `Resources/fonts` and `design/fonts`); from Windows, not shipped: Bahnschrift,
  Georgia, Impact, Segoe Print, Ink Free, Consolas. Also embedded: Permanent Marker (Apache License 2.0, Copyright (c)
  2010 by Font Diner, Inc.; licence text in `Resources/fonts/PermanentMarker-LICENSE.txt`). Bebas Neue and Permanent
  Marker have one weight only.
- **Analysis** (lock-free copy from the audio thread, analysed outside it): 2048-point FFT, 64 log bins
  30 Hz – 16 kHz, band energies low 20–150 Hz / mid 150–2000 Hz / high 2–16 kHz, and impacts from the drums only.
  A kick is a fast jump of the low band (below ~100 Hz) together with a stroke in the mids or highs, or a low jump
  that decays again; a snare is a broadband (noise-like) rise in the mids and highs; hi-hats give the sparkles.
  Notes that start or are held (bass, vocals, pads) raise only their harmonics and are ignored. The video export
  looks 160 ms ahead and is a little more exact than the live preview. Sensitivity in the settings.
- **Looks** (factory presets): YouTube music video, Podcast cover, Lyric card, Neon tunnel, Synth terrain,
  Particle storm, Calm ring, Star dust, and eight themes with their own background (Synthwave, Lo-fi, City, Space,
  Abstract, Forest, Beach, Vaporwave).

## Video export

"Render MP4" renders the recording (or the section selected with Shift-drag in View) offline, frame by frame, and
writes an MP4 with H.264 (High profile, 12 Mbit/s at 1080p30, 16 Mbit/s at 1080p60) and AAC (192 kbit/s) through
Windows Media Foundation – no ffmpeg. 720p or 1080p, 30 or 60 fps. Progress and cancel on the button; a cancelled
render leaves no half file. Rendering continues when the plugin window is closed. Sample rates other than
44.1 / 48 kHz are converted to 48 kHz (AAC). Workflow: ARM, play the song in the DAW, then render; or drop an audio
file.

## Build

- `cmake -S . -B build -A x64` and `cmake --build build --config Release`
- Test build for the DAW: `cmake -S . -B build-test -A x64 -DPB_TEST_BUILD=ON` (named "FH Viewer (test)")
- Tests: `ctest --test-dir build -C Release` (`PbViewerTest`: colour mapping, tap, waveform data, analysis;
  `PbViewerPluginTest`: whole plugin, bit-exact pass-through, themes, fonts, oscilloscope link, offline render to a valid MP4 of the expected length)
- Sample video: `build/Release/PbViewerPluginTest.exe --sample shots/sample.mp4 12 0` (seconds, look index)
- Editor images: `PB_DEMO=1`, `PB_LANG=en|de`, `PB_DEMO_VIEW=video|export|settings`,
  `PB_DEMO_PRESET=<look index>`, `PB_DEMO_LAYER` (0 visual, 1 background, 2 waveform, 3 shapes, 4 text, 5 looks),
  `PB_DEMO_VISUAL`, `PB_DEMO_SCENE`, `PB_DEMO_FONT`, `PB_DEMO_ZOOM="start,end"`, then
  `build/Release/PbViewerEditorSnapshot.exe shots/x.png dark|light`
- `kit/` and `design/` are copies of the shared kit and design system; they are changed only at their source.

## Limits

- Windows only (WGL, Media Foundation). Needs a graphics driver with OpenGL 3.0; without it the canvas shows a message
  and video export fails with that message. Windows N editions need the Media Feature Pack for H.264/AAC.
- Recording up to 5 minutes (memory is reserved on the first recording, about 115 MB at 48 kHz).
- The preview runs at the editor rate (30 Hz); the video uses the same analysis at 30/60 fps, so it looks the same.
