CHECKS += check-usbfed
#| a GKD Pixel 2 fed by another ZyperOS handheld's port (the Link Cable, T-82) takes the stock
#| 450 mA, a computer's port keeps its 1.5 A: S40usbgadget's configuration 2, "Fed by a handheld",
#| the same NCM function at 450 mA after configuration 1 (a computer's), usbrole's
#| `UR_FED_CONFIG` and the Pixel 2's `FED_INPUT_UA` matching it; the kernel's gadget
#| "configuration" set before the state that wakes usbrole, and usbrole picking it on the other
#| end at the generic driver's bind; the RK817's `input_current_limit` written as a cap for the
#| cable in, let go at plug-in and plug-out, refused with none, and `rk817_ilim_pick` out of its
#| patch run for every port and cap; the launcher bringing usb0 up for a gadget usbrole bound

check-usbfed:
	@sh tools/usbfed-check.sh
