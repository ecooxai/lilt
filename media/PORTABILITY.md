# Native media portability

The C media code has Linux runtime tests. A successful cross-platform compile or
a Linux run of fallback code does not demonstrate macOS or Android operation.

On macOS, a GUI launch may not inherit the shell PATH. The launcher checks the
two fixed helper names, ffmpeg and ffprobe, then on Darwin also tries Homebrew
bin and opt/ffmpeg/bin under /opt/homebrew and /usr/local. This never starts a
login shell or changes the browser environment. The optional SDL2 output driver
looks in both prefixes. Video without audio does not require SDL2.

For an actual Mac check:

1. Compile the media C sources with GTK 3 (Quartz), GIO and Cairo. Confirm a
   native GUI launch can locate the expected codec helpers without a terminal.
2. Run **media/tests/portability.sh** from the repository root. This invokes
   only headless, synthetic clip tests. It creates an isolated build subdirectory
   and exercises the portable unlinked-file and pipe/fcntl paths even on Linux,
   without turning off Linux child limits. It checks deterministic tool lookup,
   MP4/WebM frames, presentation time, seeking, EOF, invalid media, cancellation
   and temporary file cleanup. It does not claim a native Mac run.
3. Test the native app with local synthetic media in a controlled session,
   verifying rendering, pause, seek and shutdown. For audio regression use
   **media/tests/player-audio.sh**, which insists on SDL2 dummy output.
   Include both Intel and Apple Silicon packaging checks as needed.

Before distributing a signed app, verify codesigning, hardened runtime,
sandbox and child-process behavior on an actual Mac. Homebrew lookup alone is
not a bundle or sandbox strategy. The Linux child address-space cap is not
present on Darwin. Do not substitute synthetic media for capture permissions
or claim browser capture support from these tests.
