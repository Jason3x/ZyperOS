CHECKS += check-splashbright
#| the backlight value plastron's splash lights the panel at (`zybright` on the kernel's line, from
#| theme.txt): within the backlight's maximum, and none for `-`, 0, a word or a value above it; the
#| same for splash-fb.c's display engine (the Brick's and Smart Pro's `/dev/disp`), and each splash
#| sets it before its first light; on that display engine a card that keeps none yet (`-`, its first
#| start) lights at the middle rung of `src/device/brick_levels.h`, read from that header (splash.mk),
#| brighter than each device tree's `lcd_backlight`, and the launcher's fallback rung
