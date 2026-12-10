CHECKS += check-libco
#| the libco ScummVM's core is built with (`mk/build-scummvm.sh`, libretro-common's
#| `libco/aarch64.c` with `mk/patches/scummvm-libco-aarch64-fpregs.patch`) keeps d8-d15 across
#| `co_switch`, both ways (`tools/libco-check.c`): both files come out of the patch, the side
#| before must be the pin's own file and must fail (it lost all eight at every switch, and King's
#| Quest I crashed in its first transition), the patched one must pass. Runs on an aarch64
#| computer (CI's macOS job) or with `aarch64-linux-gnu-gcc` and `qemu-aarch64`; elsewhere it
#| says it skipped

check-libco:
	@sh tools/libco-check.sh
