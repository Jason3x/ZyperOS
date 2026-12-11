package io.github.jason3x.zyperflasher

/**
 * Réglages du projet — à adapter.
 *
 * La release stable v1.1.1 de ZyperOS contient une image par console :
 * ZyperOS-v1.1.1-{pixel2,brick,r36s,smartpro}.img.xz, plus SHA256SUMS.
 */
object ZyperConfig {
    const val RELEASES_OWNER = "tarikbc"
    const val RELEASES_REPO = "ZyperOS"

    /** Fichier de sommes SHA-256 attaché à la release (format `hash  nom`). */
    const val CHECKSUM_ASSET = "SHA256SUMS"

    const val FILE_PROVIDER_SUFFIX = ".zyperfiles"

    // --- Partition de démarrage ZyperOS (R36S) : boot.scr lit /r36s-boot.txt (lignes CLE=VALEUR, # = commentaire) ---
    const val BOOT_FILE = "r36s-boot.txt"
    const val PANEL_KEY = "zy_panel"          // -> overlays/panel-<valeur>.dtbo
    const val DTB_KEY = "zy_dtb"               // -> /<slot>/<valeur>  (slot = a ou b, voir bootstate.txt)
    const val OVERLAYS_DIR = "overlays"
    const val PANEL_DEFAULT = "4"              // setenv zy_panel_default 4 dans boot.scr
    /** Ordre d'essai conseillé par r36s-boot.txt quand l'écran reste noir : 0, 4v22, 2, 3, 1. */
    val PANEL_TRY_ORDER = listOf("4", "0", "4v22", "2", "3", "1")
}
