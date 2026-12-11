package io.github.jason3x.zyperflasher

import android.app.Application
import android.net.Uri
import androidx.lifecycle.AndroidViewModel
import androidx.lifecycle.viewModelScope
import eu.depau.etchdroid.R
import kotlinx.coroutines.Dispatchers
import kotlinx.coroutines.flow.MutableStateFlow
import kotlinx.coroutines.flow.StateFlow
import kotlinx.coroutines.flow.asStateFlow
import kotlinx.coroutines.flow.update
import kotlinx.coroutines.launch
import kotlinx.coroutines.withContext
import java.io.IOException

data class UiState(
    val tab: Int = 0,
    val handheld: Handheld? = null,
    /** Console de la carte déjà flashée, choisie dans l'onglet « Après le flashage » (prioritaire sur [handheld]). */
    val cardConsole: Handheld? = null,
    /** true si la console a été reconnue d'après le nom de la partition (la carte « Console » est alors masquée). */
    val cardDetected: Boolean = false,
    /** true : dès que l'image est prête, ouvrir l'écriture sans demander un second appui. */
    val autoLaunch: Boolean = false,
    /** true juste après un flash réussi : l'onglet « Après le flashage » guide vers l'ajout des fichiers fermés. */
    val postFlash: Boolean = false,
    /** true : les fichiers fermés ont déjà été mis dans l'image avant l'écriture (rien à faire après le flash). */
    val closedInjected: Boolean = false,
    /** Relire la carte après l'écriture (EtchDroid) : plus long mais détecte une carte ou un lecteur défaillant. */
    val verify: Boolean = true,
    /** Écran R36S choisi avant l'écriture : la ligne zy_panel= est écrite dans l'image elle-même (null = ne rien changer). */
    val preBoard: R36sBoard? = null,
    /** true si la partition contient les panels de la famille RK3326 (R36S / Pixel 2) : ce n'est donc pas un TrimUI. */
    val notTrimui: Boolean = false,
    val mode: InstallMode? = InstallMode.ERASE_INSTALL,
    val fetching: Boolean = false,
    val stage: Stage? = null,
    val done: Long = 0,
    val total: Long = -1,
    val prepared: PreparedImage? = null,
    val bootTree: Uri? = null,
    // Partition de démarrage : panel (overlay) et device tree
    val panels: List<String> = emptyList(),
    val currentPanel: String? = null,
    val selectedPanel: String? = null,
    val dtbNames: List<String> = emptyList(),
    val currentDtb: String? = null,
    val selectedDtb: String? = null,
    val scanning: Boolean = false,
    val boardId: String? = null,
    // Fichiers propriétaires (Brick / Smart Pro)
    val closedDevice: Handheld = Handheld.BRICK,
    val closedBusy: Boolean = false,
    val closedDone: Int = 0,
    val closedTotal: Int = 0,
    // Profils avancés (assets/patch_profiles.json)
    val profiles: List<PatchProfile> = emptyList(),
    val selectedProfileId: String? = null,
    val patching: Boolean = false,
    val patchLog: List<String> = emptyList(),
    val error: String? = null,
)

private val R36S_PANELS = setOf("0", "1", "2", "3", "4", "4v22")

class ZyperViewModel(app: Application) : AndroidViewModel(app) {
    private val _state = MutableStateFlow(UiState(profiles = BootPatcher.loadProfiles(app)))
    val state: StateFlow<UiState> = _state.asStateFlow()

    private val progress: ProgressCallback = { stage, done, total ->
        _state.update { it.copy(stage = stage, done = done, total = total) }
    }

    private fun fail(e: Throwable) {
        _state.update {
            it.copy(stage = null, fetching = false, patching = false, scanning = false, closedBusy = false,
                error = e.message ?: e.toString())
        }
    }

    // ---------------- Étape 1 : image ----------------

    fun setTab(tab: Int) = _state.update { it.copy(tab = tab) }

    /**
     * Nettoyage automatique du cache.
     * [all] = true après un flash réussi : l'image n'est plus utile.
     * Sinon (démarrage à froid) : on ne supprime que ce qui date de plus de 12 h.
     */
    fun cleanCache(all: Boolean) {
        val app = getApplication<Application>()
        if (all) _state.update { it.copy(prepared = null) }
        viewModelScope.launch(Dispatchers.IO) {
            try {
                ImageRepository.purgeCache(app, if (all) 0L else 12L * 3600 * 1000)
            } catch (_: Exception) {
            }
        }
    }

    fun selectHandheld(h: Handheld) {
        // Les fichiers propriétaires ne concernent que le Brick et le Smart Pro : on suit le choix de console
        _state.update {
            it.copy(
                handheld = h, cardConsole = null, prepared = null, error = null,
                closedDevice = if (h.needsClosedFiles) h else it.closedDevice
            )
        }
    }

    /** Onglet « Après le flashage » : à quelle console appartient la carte (sans toucher à l'image préparée). */
    fun selectCardConsole(h: Handheld) {
        _state.update {
            it.copy(cardConsole = h, closedDevice = if (h.needsClosedFiles) h else it.closedDevice)
        }
    }

    fun selectMode(m: InstallMode) {
        _state.update { it.copy(mode = m, prepared = null, error = null) }
    }

    /** Dernière release stable -> image de la console -> SHA-256 -> décompression. */
    fun selectPreBoard(b: R36sBoard?) = _state.update { it.copy(preBoard = b) }

    // Images déjà modifiées pendant cette session : si l'utilisateur repasse à « pas sûr », on remet le panel par défaut
    private val patchedImages = mutableSetOf<String>()

    /**
     * R36S : écrit zy_panel= dans r36s-boot.txt DIRECTEMENT dans le fichier image (partition FAT de démarrage),
     * avant l'écriture sur la carte. Comme sur le PC : la carte n'a pas besoin d'être montée ensuite.
     * [launch] n'est appelé que si tout s'est bien passé.
     */
    fun patchThen(image: PreparedImage, launch: () -> Unit) {
        val s = _state.value
        val key = image.file.path
        val needed = s.handheld == Handheld.R36S && (s.preBoard != null || key in patchedImages)
        if (!needed) {
            launch()
            return
        }
        val app = getApplication<Application>()
        val panel = s.preBoard?.panel ?: ZyperConfig.PANEL_DEFAULT
        viewModelScope.launch {
            try {
                withContext(Dispatchers.IO) {
                    ImageBootEditor.setKey(image.file, ZyperConfig.BOOT_FILE, ZyperConfig.PANEL_KEY, panel)
                }
                patchedImages.add(key)
                launch()
            } catch (e: Exception) {
                _state.update { it.copy(error = app.getString(R.string.zy_err_preboard, e.message ?: e.toString())) }
            }
        }
    }

    fun setVerify(on: Boolean) = _state.update { it.copy(verify = on) }

    fun setPostFlash(v: Boolean) = _state.update {
        it.copy(postFlash = v && !it.closedInjected && (it.cardConsole ?: it.handheld)?.needsClosedFiles == true)
    }

    fun consumeAutoLaunch() = _state.update { it.copy(autoLaunch = false) }

    fun downloadAndPrepare(autoLaunch: Boolean = false) {
        val h = _state.value.handheld ?: return
        val app = getApplication<Application>()
        _state.update { it.copy(error = null, prepared = null, fetching = true, stage = null, done = 0, total = -1, autoLaunch = false, closedInjected = false) }
        viewModelScope.launch {
            try {
                val release = ImageRepository.fetchLatestRelease(app)
                val asset = release.imageFor(h)
                    ?: throw IOException(app.getString(R.string.zy_err_no_image, h.displayName))
                _state.update { it.copy(fetching = false, stage = Stage.DOWNLOAD, total = asset.size) }
                val p = ImageRepository.prepareFromRelease(
                    app, asset, release.checksums, progress,
                    nameSuffix = if (_state.value.mode == InstallMode.UPDATE_CARD) "-update" else ""
                )
                // Brick / Smart Pro : fichiers fermés téléchargés, vérifiés, puis mis DANS l'image avant l'écriture.
                // Comme sur PC : plus d'étape après le flash ni de partition à remonter.
                var injected = false
                var injectError: String? = null
                if (h.needsClosedFiles) {
                    _state.update { it.copy(stage = null, closedBusy = true, closedDone = 0, closedTotal = 0) }
                    try {
                        val files = ClosedFiles.downloadAll(app, h) { done, total ->
                            _state.update { st -> st.copy(closedDone = done, closedTotal = total) }
                        }
                        withContext(Dispatchers.IO) { ImageBootEditor.addFiles(p.file, ClosedFiles.FOLDER, files) }
                        injected = true
                    } catch (e: Exception) {
                        // L'image reste utilisable : l'utilisateur peut écrire quand même et ajouter les fichiers ensuite
                        injectError = e.message ?: e.toString()
                    }
                }
                _state.update {
                    it.copy(
                        stage = null, closedBusy = false, prepared = p, closedInjected = injected,
                        autoLaunch = autoLaunch && injectError == null, error = injectError ?: it.error,
                    )
                }
            } catch (e: Exception) {
                fail(e)
            }
        }
    }

    fun importLocal(uri: Uri) {
        _state.update { it.copy(error = null, prepared = null, stage = Stage.EXTRACT, done = 0, total = -1, autoLaunch = false, closedInjected = false) }
        viewModelScope.launch {
            try {
                val p = ImageRepository.prepareFromUri(getApplication<Application>(), uri, progress)
                _state.update { it.copy(stage = null, prepared = p, autoLaunch = true) }
            } catch (e: Exception) {
                fail(e)
            }
        }
    }

    // ---------------- Étape 3 : partition de démarrage ----------------

    fun setBootTree(uri: Uri) {
        _state.update {
            it.copy(bootTree = uri, cardDetected = false, notTrimui = false, patchLog = emptyList(), panels = emptyList(), dtbNames = emptyList(),
                currentPanel = null, selectedPanel = null, currentDtb = null, selectedDtb = null, error = null)
        }
        scanBoot()
    }

    /** Lit les panels (overlays/), les DTB et les valeurs actuelles de zy_panel / zy_dtb. */
    fun scanBoot() {
        val tree = _state.value.bootTree ?: return
        val app = getApplication<Application>()
        _state.update { it.copy(scanning = true, error = null) }
        viewModelScope.launch {
            try {
                // Le nom de la partition (R36SBOOT, BRICKBOOT…) indique la console : on la sélectionne seule
                val detected = withContext(Dispatchers.IO) { BootPatcher.detectHandheld(app, tree) }
                if (detected != null) selectCardConsole(detected)
                _state.update { it.copy(cardDetected = detected != null) }
                val r = withContext(Dispatchers.IO) {
                    Triple(
                        BootPatcher.listPanels(app, tree),
                        BootPatcher.listDtbNames(app, tree),
                        BootPatcher.readKey(app, tree, ZyperConfig.BOOT_FILE, ZyperConfig.PANEL_KEY) to
                                BootPatcher.readKey(app, tree, ZyperConfig.BOOT_FILE, ZyperConfig.DTB_KEY)
                    )
                }
                val (panels, dtbs, current) = r
                // Secours si le nom de la partition n'est pas lisible : les panels 0,1,2,3,4,4v22 n'existent que sur RK3326
                val rk3326 = panels.any { p -> p in R36S_PANELS }
                if (rk3326) _state.update { it.copy(notTrimui = true) }
                _state.update {
                    it.copy(
                        scanning = false, panels = panels, dtbNames = dtbs,
                        currentPanel = current.first, currentDtb = current.second,
                        selectedPanel = current.first ?: ZyperConfig.PANEL_DEFAULT.takeIf { d -> d in panels },
                        selectedDtb = current.second,
                        patchLog = if (panels.isEmpty() && dtbs.isEmpty())
                            listOf(app.getString(R.string.zy_scan_empty))
                        else emptyList()
                    )
                }
            } catch (e: Exception) {
                fail(e)
            }
        }
    }

    fun selectPanel(name: String) = _state.update { it.copy(selectedPanel = name, boardId = null) }

    /** Une carte mère -> son panel (table de ZyperOS Installer). null = « pas sûr » : panel par défaut. */
    fun selectBoard(board: R36sBoard?) {
        _state.update {
            val panel = board?.panel ?: ZyperConfig.PANEL_DEFAULT
            if (it.panels.isEmpty() || panel in it.panels) it.copy(boardId = board?.id ?: "", selectedPanel = panel)
            else it
        }
    }

    fun selectClosedDevice(h: Handheld) = _state.update { it.copy(closedDevice = h) }

    fun addClosedFiles() {
        val s = _state.value
        val tree = s.bootTree ?: return
        val device = s.closedDevice
        val app = getApplication<Application>()
        _state.update { it.copy(closedBusy = true, closedDone = 0, closedTotal = 0, patchLog = emptyList(), error = null) }
        viewModelScope.launch {
            try {
                val list = ClosedFiles.fetchList(app, device)
                _state.update { it.copy(closedTotal = list.size) }
                val n = ClosedFiles.install(app, tree, list) { done, total ->
                    _state.update { st -> st.copy(closedDone = done, closedTotal = total) }
                }
                _state.update {
                    it.copy(closedBusy = false, patchLog = listOf(app.getString(R.string.zy_log_closed, n, ClosedFiles.FOLDER)))
                }
            } catch (e: Exception) {
                fail(e)
            }
        }
    }

    fun selectDtb(name: String) = _state.update { it.copy(selectedDtb = name) }

    fun applyPanel() = applyKey(ZyperConfig.PANEL_KEY, _state.value.selectedPanel)

    fun applyDtb() = applyKey(ZyperConfig.DTB_KEY, _state.value.selectedDtb)

    private fun applyKey(key: String, value: String?) {
        val tree = _state.value.bootTree ?: return
        if (value.isNullOrEmpty()) return
        val app = getApplication<Application>()
        _state.update { it.copy(patching = true, patchLog = emptyList(), error = null) }
        viewModelScope.launch {
            try {
                val line = withContext(Dispatchers.IO) {
                    BootPatcher.setKey(app, tree, ZyperConfig.BOOT_FILE, key, value)
                }
                _state.update {
                    it.copy(
                        patching = false, patchLog = listOf(line),
                        currentPanel = if (key == ZyperConfig.PANEL_KEY) value else it.currentPanel,
                        currentDtb = if (key == ZyperConfig.DTB_KEY) value else it.currentDtb,
                    )
                }
            } catch (e: Exception) {
                fail(e)
            }
        }
    }

    // ---------------- Profils avancés ----------------

    fun selectProfile(id: String) = _state.update { it.copy(selectedProfileId = id) }

    fun applyPatch() {
        val s = _state.value
        val tree = s.bootTree ?: return
        val profile = s.profiles.firstOrNull { it.id == s.selectedProfileId } ?: return
        val app = getApplication<Application>()
        _state.update { it.copy(patching = true, patchLog = emptyList(), error = null) }
        viewModelScope.launch {
            try {
                val log = withContext(Dispatchers.IO) { BootPatcher.apply(app, tree, profile) }
                _state.update { it.copy(patching = false, patchLog = log) }
            } catch (e: Exception) {
                fail(e)
            }
        }
    }
}
