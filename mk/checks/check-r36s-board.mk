CHECKS += check-r36s-board
#| the R36S's plastron board holds what its own firmware proves: the headphone jack's line in
#| ZyperOS's device tree is gpio2 PC6 active low on `/rk817-sound`, as the tree the stock card
#| boots has it (ROCKNIX's tree, beside it, has that node and says active high); the launcher
#| reads no jack (`RK_JACK 0`: the line reads high with headphones in and with none, on V21 and
#| V12), nor does Diatom's R36S port, so the home and a game keep the speaker's volume window;
#| where a device reads the switch, the launcher logs each change of it and the headphones mark
#| reads the same switch; the card's log follows the line's level, pull and interrupts; and
#| jackswitch holds the output at HP
