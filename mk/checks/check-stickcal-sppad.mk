CHECKS += check-stickcal-sppad
#| The TrimUI Smart Pro's sticks as the stick calibration drives them
#| (`src/device/sppad_sticks.c`), against sppad's own side (`tools/sppad_frame.c`) on a socket:
#| said calibrated only while sppad's socket is there; before any calibration each direction
#| learning, read as minus the gain its first reach comes to; the measure's readings their
#| distance from the centre, each way's furthest kept under its own key and given back as that
#| way's gain, so 99% of each way is its end with its sign and 90% short of it; a cancel putting
#| back exactly what was there, Try It's Y between that and the calibration, Reset learning every
#| way again; sppad not answering taking nothing and waiting no more than 300 ms a question; one
#| full scale, eight ways and 1000 for both sides
