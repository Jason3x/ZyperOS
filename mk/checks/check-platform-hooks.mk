CHECKS += check-platform-hooks
#| the platform layer's contract (`src/platform.h`, "Who defines each function"): every `plat_` and `device_`
#| declaration of the seam marked required, optional (with its default) or shared; each device's platform file
#| defines every required one and no shared one; `src/platform_default.c` holds one weak default for each
#| optional one; and a platform file with the required hooks alone links with the defaults, nothing left undefined

check-platform-hooks:
	@python3 tools/platform-hooks-check.py
