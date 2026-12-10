CHECKS += check-wifi-start
#| Wi-Fi's start and stop scripts (plastron's `/etc/init.d/wpa_supplicant`): the Pixel 2's and the
#| R36S's (board/px2), and the Brick's and the Smart Pro's (board/brick), each against stand-ins for
#| wpa_supplicant, wpa_cli, ifconfig, wifi-dhcp, the Pixel 2's watcher and the Brick's insmod,
#| rmmod, dmesg and chip firmware: start brings up one supplicant with the DHCP client's owner, and
#| none while one answers; stop ends it and takes its PID file away (on the Brick, the chip's
#| module out after); nothing a start leaves running keeps the script's lock, so a stop right after
#| it returns; two starts at once start one supplicant, both succeed, its PID file names it and a
#| stop after them ends it (the stand-in, as wpa_supplicant 2.11, removes its -P file as it gives
#| up on a control socket another one has); on the Brick, a stop while radio loads the chip's modules waits for it, and a start or
#| radio whose chip module does not load says on standard error (the log, by its callers) the XR829
#| driver's kernel lines from its last load only and, with no wlan0, each of the chip's firmware
#| files against the image's list (whole, damaged with both sums, or missing) and how to put them
#| back, where a start and a radio that worked read neither the kernel's log nor a file's bytes;
#| flock is the computer's, or one in perl on macOS

check-wifi-start:
	@sh tools/wifi-start-check.sh
