package io.github.jason3x.zyperflasher

/** Carte mère R36S -> valeur de zy_panel. Table reprise de installer/src-tauri/src/r36s.rs (ZyperOS Installer). */
data class R36sBoard(val id: String, val name: String, val panel: String)

object R36sBoards {
    val all = listOf(
        R36sBoard("v12-panel4", "R36S-V12 · panel 4", "4"),
        R36sBoard("v12-panel0", "R36S-V12 · panel 0", "0"),
        R36sBoard("v21", "R36S-V21", "4v22"),
        R36sBoard("v21-2537", "R36S-V21 2537 / 2547", "4"),
        R36sBoard("v22", "R36S-V22", "4v22"),
        R36sBoard("v30", "R36S-V30", "4v22"),
        R36sBoard("hl-r36h-v20", "HL-R36H-V20", "4"),
        R36sBoard("hl-r36h-v21", "HL-R36H-V21", "4v22"),
        R36sBoard("y02", "R36S-Y02", "0"),
        R36sBoard("r36xx-v21", "R36XX-V21", "4v22"),
        R36sBoard("rk3326-d3", "RK3326-D3", "4"),
    )
}
