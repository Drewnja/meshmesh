# M9 notification melodies

The M9 has a passive buzzer driven through an NPN transistor on GPIO9. The 4 kHz resonant frequency favours high notes. It can play one pitch at a time. See the interface spreadsheet in the [Elecrow repository](https://github.com/Elecrow-RD/ThinkNode_M9_Communication_Terminal_with_Full_Keyboard_2.4inch_LCD).

## Controls

**Settings → Melodies** holds ten presets and up to eight user melodies. **OK** selects and plays a melody. **Space** previews or stops it. **E** edits a user melody or copies a preset. **N** creates one. **DEL** deletes a user melody.

Edit the entire RTTTL string, for example `Bell:d=8,o=7,b=140:c,8e6.,g#,p`. Move the cursor with the arrows and erase with **DEL**. Preview with **Space** in the notes or **@** in the name. After the name use **+**, **-** or **_** to enter an equals sign. **OK** saves and **Back** asks about unsaved edits. Errors block playback and saving and move the cursor to the problem. **Home** retains an unsaved draft until restart.

Names are limited to 15 characters. A melody can contain up to 400 characters and last up to 30 seconds. Durations range from 1 to 64, octaves from 4 to 8, and tempo from 25 to 900. Defaults are `d=4,o=6,b=63`.

## Implementation

`src/M9Tones.cpp` uses a one-shot ESP timer for note changes. The buzzer owns LEDC channel 0, separate from backlight channel 7. Short UI sounds queue behind melodies. Incoming alerts respect chat settings and do not interrupt a preview. Turning off Sound silences playback at the next note boundary.

The selection and custom tones are stored in LittleFS at `/meshmesh/tones.bin` with a checksum and temporary file. Append new presets to preserve existing indexes.

Run `sh tests/m9tones_host/run.sh` and `M9_TONES_CHECK=1 bash tools/ui_preview/build.sh m9 OUT`. Loudness and timbre still require a physical M9.
