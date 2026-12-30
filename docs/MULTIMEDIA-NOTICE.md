# Multimedia runtime

Animated wallpapers use Qt Multimedia with its FFmpeg backend. Videos are
decoded locally, looped and rendered without an audio output. No external
service or music generator is involved.

The Windows SDK dependencies come from the MSYS2 UCRT64 packages
`mingw-w64-ucrt-x86_64-qt6-multimedia` and
`mingw-w64-ucrt-x86_64-qt6-multimedia-ffmpeg`, with FFmpeg and their dynamically
linked dependencies. Source packages/build recipes:

- <https://github.com/msys2/MINGW-packages/tree/master/mingw-w64-qt6-multimedia>
- <https://github.com/msys2/MINGW-packages/tree/master/mingw-w64-ffmpeg>
- <https://www.qt.io/development/download-open-source>
- <https://ffmpeg.org/download.html>

These libraries keep their original licenses. Applicable SDK-provided notices
are distributed in the package's `licenses` directory. FFmpeg's configuration
and license output are included there when the portable package is created.
