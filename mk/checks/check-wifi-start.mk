CHECKS += check-wifi-start
#| Wi-Fi's start and stop on the Pixel 2 and the R36S (plastron's px2 `/etc/init.d/wpa_supplicant`)
#| against stand-ins for wpa_supplicant, wpa_cli, ifconfig, the watcher and wifi-dhcp: start brings
#| up one supplicant with its watcher and the DHCP client's owner, and none while one answers; stop
#| ends it and takes its PID file away; nothing a start leaves running keeps the script's lock, so a
#| stop right after it returns; two starts at once start one supplicant, both succeed, its PID file
#| names it and a stop after them ends it (the stand-in, as wpa_supplicant 2.11, removes its -P file
#| as it gives up on a control socket another one has); flock is the computer's, or one in perl on
#| macOS

check-wifi-start:
	@sh tools/wifi-start-check.sh
