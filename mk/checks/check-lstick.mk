CHECKS += check-lstick
#| MENU > Left Stick as D-pad (`src/lstick.h`): every system in `config/systems.cfg` decided (its
#| controllers had no stick, `lstick|tag|dpad`, or it keeps its stick), `lstick=dpad` sent for the NES
#| and PICO-8 with the setting On on a handheld with a left stick and never Off, without one, or for
#| the N64; the R36S and the Smart Pro have the row, the Pixel 2 and the Brick not; Diatom's stick as
#| the d-pad held and let go at the launcher's own places (`src/stickpad.h`); and your PICO-8's lines
#| with the left stick as SDL's `leftx` and `lefty` where the stick is ABS_X and ABS_Y
