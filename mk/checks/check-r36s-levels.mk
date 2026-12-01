CHECKS += check-r36s-levels
#| the R36S's volume and brightness steps (src/device/r36s_levels.h) and the boost past their
#| top: the speaker's position 20 is the old window's position 10, the loudest a tester on a V21
#| board called safe (raw 206), with the Pixel 2's speaker span under it (read from
#| src/device/pixel2_levels.h), even steps of about 1.8 dB, position 1 raw 114; the jack's top
#| the stock kernel's ceiling (ArkOS's "Playback Volume" from register 0x12, raw 237) over the
#| Pixel 2's EarPods floor, position 1 raw 75; no position on either past that ceiling; the
#| volume boost six cells of 3 dB behind a limiter under full scale, so its peak stays under
#| the speaker's top and over 10 dB under the stock ceiling; twelve backlight rungs in equal
#| ratios from the stock firmware's lowest, 2 (brightnessctl -n2), to 255, the gamma table
#| dimming none of them (`panelgamma_raw_for`) where the Pixel 2's 9 and 13 still dim; the
#| brightness boost three lift cells on the table; and Diatom's R36S port (diatom/port/r36s.c)
#| holding the same numbers, src/device/r36s.c naming the header
