package io.github.jason3x.zyperflasher

/**
 * Consoles proposées, comme dans ZyperOS Installer (Windows / macOS / Linux).
 * [id] = suffixe de l'image dans la release : ZyperOS-v<version>-<id>.img.xz
 * [bootLabel] = nom de la partition de démarrage de ses cartes (sert à reconnaître une carte).
 * [brickLayout] = disposition GPT du Brick (mise à jour dès 128 Ko) ; sinon MBR du Pixel 2 (dès 32 Ko).
 * [needsClosedFiles] = GPU Imagination + firmware Wi-Fi XRadio, que ZyperOS ne redistribue pas
 * (dossier closed/ de la partition de démarrage).
 */
enum class Handheld(
    val id: String,
    val displayName: String,
    val bootLabel: String,
    val brickLayout: Boolean,
    val needsClosedFiles: Boolean,
) {
    PIXEL2("pixel2", "GKD Pixel 2", "PX2BOOT", false, false),
    BRICK("brick", "TrimUI Brick", "BRICKBOOT", true, true),
    R36S("r36s", "R36S", "R36SBOOT", false, false),
    SMARTPRO("smartpro", "TrimUI Smart Pro", "SMARTBOOT", true, true),
}

/** Les trois actions de ZyperOS Installer. */
enum class InstallMode { ERASE_INSTALL, UPDATE_CARD, IMAGE_FILE }
