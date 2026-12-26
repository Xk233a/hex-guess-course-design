# Console artwork and audio

The console portraits use the campus illustration supplied by the user. The full figure is in `portrait.h`. The companion in `companion.h` uses the same palette, with five expressions drawn for six sizes (12, 16, 20, 24, 30 and 38 pixels). Each terminal cell displays two vertical pixels.

`landscapes.h` contains original indexed pixel art for the two difficulty cards. Each scene has three sizes. The lake and cabin mark Easy, and the volcano marks Hard. `tui_scenery.c` draws the background, ringed planet, gamepad, cat and rabbit. `tui_terminal.c` supplies their colors for true-color and 16-color consoles. The artwork is compiled into the game.

The sixteen WAV effects in audio/ come from CC0 source files in two libraries. Audio IDs and hashes are listed in audio/sources.md. The original SOURCE.txt notices are included alongside the files.

Classroom background music is downloaded during a local build.ps1 -ClassroomMusic build. See audio/sources.md for sources and use terms. Music files stay in the ignored build/ directory and are embedded in the resulting executable.
