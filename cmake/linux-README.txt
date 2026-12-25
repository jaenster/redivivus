Redivivus for Linux
===================

Diablo II 1.14d recovered as source that builds, compiled natively for Linux (x86_64 or arm64):
the game on SDL3 and the Win32Posix layer, and the dedicated server.

  diablo2         the game. Renders with D2OpenGL (an OpenGL 2.1 compatibility context)
                  by default; where no such context opens (no GL, or one older than 2.1)
                  it says so and renders in software (D2Uni) instead. -nogl asks for
                  software rendering, -opengl for OpenGL without falling back. -w runs
                  in a window.
  d2host          the dedicated game server, headless: no window, no sound, no SDL.
  include/, lib/  the game server as a library with a C API (redivivus/server.h,
                  libredivivus_server.so and .a, lib/pkgconfig): a host brings its own realm.
                  See SERVER-API.md.
  libSDL3.so.0    SDL3, found beside the programs before the system's.

The game alone also comes as one file, redivivus-linux-<arch>.AppImage, which needs glibc 2.35
(Ubuntu 22.04, Debian 12, Fedora 36) and libGL: make it executable and start it. Where the system
has no FUSE, --appimage-extract-and-run starts it too.

The game data is not included: it needs the .mpq files of your own Diablo II 1.14d install
(d2data.mpq, d2exp.mpq, d2char.mpq, d2sfx.mpq ...). They are looked for in, in order:

  $D2_MPQ_DIR
  the folder holding diablo2, or the .AppImage
  $XDG_DATA_HOME/Diablo II (default ~/.local/share/Diablo II)
  the folder chosen when the game asked for it (kept in Win32Posix.ini)

Saves, Registry.ini and Win32Posix.ini are kept in $XDG_DATA_HOME/Diablo II
(D2_INSTALL_DIR names another folder); mods in its mods/ folder or beside the program.

The game in this archive needs glibc 2.39 or later (Ubuntu 24.04, Debian 13, Fedora 40), libGL and libGLU.

The server (d2host, lib/) needs no SDL, no X11 or Wayland, no GL and no audio library: only
libc, libm, libstdc++ and libgcc_s, as Ubuntu 24.04 or Debian 13 has them, so it runs in a slim
container such as debian:trixie-slim or gcr.io/distroless/cc-debian13. Mount the MPQs and
point D2_MPQ_DIR at them; saves and Registry.ini go to $XDG_DATA_HOME/Diablo II. It listens on
TCP port 4000:

  docker run -v /path/to/mpqs:/d2data:ro -e D2_MPQ_DIR=/d2data -p 4000:4000 \
      -v "$PWD/redivivus-linux-x86_64:/opt/redivivus:ro" debian:trixie-slim /opt/redivivus/d2host
