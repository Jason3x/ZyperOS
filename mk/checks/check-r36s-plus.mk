CHECKS += check-r36s-plus
#| the R36S Plus on the R36S's card: overlays/panel-plus.dtbo is dtc's build of its .dts and holds
#| the 720x720 ST7703's lines as its stock trees have them (mode, lanes, the 19 init commands with
#| their waits in hex), written out by hand in the check, with its size 72 x 72 mm, not the trees'
#| 153 x 85; the card carries it; boot-prelude.cmd's zy_panel=plus alone names the handheld on the
#| kernel's line (zyperos.handheld=r36splus), a clone board clears it, the R36S's boot tail puts it
#| there; r36splus is a handheld the R36S's image carries. Host Python and dtc, no device

# The R36S Plus's board files (plastron/scripts/r36s-plus-check.py)
check-r36s-plus:
	@python3 -I plastron/scripts/r36s-plus-check.py
