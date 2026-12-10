CHECKS += check-r36s-clones
#| the R36S clone boards: each overlay in board/r36s/overlays/clone-*.dtbo is dtc's build of its
#| .dts and holds its board's lines as the board's stock tree in dArkOSen-R36S has them (the panel's
#| mode and init commands, its reset, its power switch or RK817 rail, the sticks' enable, the
#| speaker's amplifier, the battery), written out by hand in the check, apart from the script that
#| makes them; the card carries the clone tree and every overlay, boot-prelude.cmd's zy_clone= boots
#| them, the installer's Clone boards are the same boards and the kernel has the amplifier's driver.
#| Each overlay laid on the built clone tree is checked by the image build (post-image.sh) and
#| `make r36s-kernel`. Host Python and dtc, no device

# The R36S clone boards' overlays and their wiring (plastron/scripts/r36s-clone-check.py)
check-r36s-clones:
	@python3 -I plastron/scripts/r36s-clone-check.py
