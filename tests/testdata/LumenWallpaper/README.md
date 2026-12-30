# Wallpaper fixtures

`colors.mp4`, `colors.webm` and `colors.gif` are original test cards with a blinking square,
made by `scripts/lumen/prepare-media-fixtures.py`. They have no audio or external
artwork. Their short duration lets the tests check looping. They can be
regenerated using FFmpeg; no internet access is required.

`scenes.mp4` switches from orange to blue after two seconds. It checks that
automatic theme colors actually follow the playing media rather than just
sampling the thumbnail once. It also contains no audio.
