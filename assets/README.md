# Audio and portrait assets

The console portraits are palette indexed extractions from the campus style illustration supplied by the user. The full figure is in `portrait.h`. The cropped expressions in `companion.h` use the same palette and include five sizes for different terminal layouts.

The sixteen WAV effects in audio/ come from CC0 source files in two libraries. Audio IDs and hashes are listed in audio/sources.md. The original SOURCE.txt notices are included alongside the files.

Classroom background music is downloaded during a local build.ps1 -ClassroomMusic build. See audio/sources.md for sources and use terms. Music files stay in the ignored build/ directory and are embedded in the resulting executable.
