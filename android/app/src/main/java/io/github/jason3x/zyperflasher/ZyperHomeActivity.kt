package io.github.jason3x.zyperflasher

import android.content.Context
import android.content.Intent
import android.graphics.Color as AColor
import android.os.Bundle
import androidx.activity.ComponentActivity
import androidx.activity.SystemBarStyle
import androidx.activity.compose.setContent
import androidx.activity.enableEdgeToEdge
import androidx.activity.result.contract.ActivityResultContracts
import androidx.activity.viewModels
import androidx.compose.foundation.BorderStroke
import androidx.compose.foundation.Image
import androidx.compose.foundation.background
import androidx.compose.foundation.border
import androidx.compose.foundation.clickable
import androidx.compose.foundation.layout.Arrangement
import androidx.compose.foundation.layout.Box
import androidx.compose.foundation.layout.Column
import androidx.compose.foundation.layout.Row
import androidx.compose.foundation.layout.Spacer
import androidx.compose.foundation.layout.fillMaxSize
import androidx.compose.foundation.layout.fillMaxWidth
import androidx.compose.foundation.layout.height
import androidx.compose.foundation.layout.heightIn
import androidx.compose.foundation.layout.padding
import androidx.compose.foundation.layout.size
import androidx.compose.foundation.layout.systemBarsPadding
import androidx.compose.foundation.layout.width
import androidx.compose.foundation.rememberScrollState
import androidx.compose.foundation.shape.CircleShape
import androidx.compose.foundation.shape.RoundedCornerShape
import androidx.compose.foundation.verticalScroll
import androidx.compose.material.icons.Icons
import androidx.compose.material.icons.filled.Check
import androidx.compose.material.icons.filled.CheckCircle
import androidx.compose.material.icons.filled.Download
import androidx.compose.material.icons.filled.Folder
import androidx.compose.material.icons.filled.Image
import androidx.compose.material.icons.filled.PlayArrow
import androidx.compose.material.icons.filled.Tune
import androidx.compose.material.icons.filled.Update
import androidx.compose.material.icons.filled.Delete
import androidx.compose.material.icons.filled.Home
import androidx.compose.material.icons.filled.KeyboardArrowDown
import androidx.compose.material.icons.filled.KeyboardArrowUp
import androidx.compose.material3.AlertDialog
import androidx.compose.material3.Icon
import androidx.compose.material3.Switch
import androidx.compose.material3.TextButton
import androidx.compose.material3.LinearProgressIndicator
import androidx.compose.material3.MaterialTheme
import androidx.compose.material3.Text
import androidx.compose.material3.lightColorScheme
import androidx.compose.runtime.Composable
import androidx.compose.runtime.LaunchedEffect
import androidx.compose.runtime.collectAsState
import androidx.compose.runtime.getValue
import androidx.compose.runtime.mutableStateOf
import androidx.compose.runtime.saveable.rememberSaveable
import androidx.compose.runtime.remember
import androidx.compose.runtime.setValue
import androidx.compose.ui.Alignment
import androidx.compose.ui.Modifier
import androidx.compose.ui.draw.alpha
import androidx.compose.ui.draw.clip
import androidx.compose.ui.graphics.Brush
import androidx.compose.ui.graphics.Color
import androidx.compose.ui.graphics.vector.ImageVector
import androidx.compose.ui.layout.ContentScale
import androidx.compose.ui.res.painterResource
import androidx.compose.ui.res.stringResource
import androidx.compose.ui.text.font.FontWeight
import androidx.compose.ui.text.style.TextAlign
import androidx.compose.ui.unit.dp
import androidx.compose.ui.unit.sp
import androidx.core.content.FileProvider
import eu.depau.etchdroid.R
import eu.depau.etchdroid.ui.MainActivity
import kotlinx.coroutines.delay

/** Palette tirée du logo ZyperOS (vert #476B00, gris #525658, crème, rose). */
private object Brand {
    val Green = Color(0xFF476B00)
    val GreenDeep = Color(0xFF2F4900)
    val GreenLight = Color(0xFF5C8A00)
    val Lime = Color(0xFFA9D54D)
    val Cream = Color(0xFFF1EFE8)
    val CreamDark = Color(0xFFE4E2D8)
    val Charcoal = Color(0xFF2B2D2C)
    val Gray = Color(0xFF525658)
    val Rose = Color(0xFFD67692)
    val Pink = Color(0xFFDE929E)
    val Error = Color(0xFF9B2C2C)
    val ErrorBg = Color(0xFFFBE4E4)
}

/**
 * Même parcours que ZyperOS Installer (Windows / macOS / Linux) :
 * console -> action (Erase and install / Update card / Image file) -> image -> écriture.
 * Un second onglet, « Après le flashage », reste utilisable à tout moment.
 */
class ZyperHomeActivity : ComponentActivity() {
    private val vm: ZyperViewModel by viewModels()

    private val pickImage =
        registerForActivityResult(ActivityResultContracts.OpenDocument()) { uri ->
            if (uri != null) vm.importLocal(uri)
        }

    private val pickBootTree =
        registerForActivityResult(ActivityResultContracts.OpenDocumentTree()) { uri ->
            if (uri != null) vm.setBootTree(uri)
        }

    override fun onCreate(savedInstanceState: Bundle?) {
        val bars = SystemBarStyle.dark(AColor.rgb(0x47, 0x6B, 0x00))
        enableEdgeToEdge(statusBarStyle = bars, navigationBarStyle = bars)
        super.onCreate(savedInstanceState)
        // Démarrage à froid : on supprime les vieilles images oubliées dans le cache (> 12 h)
        if (savedInstanceState == null) vm.cleanCache(all = false)
        applyTabExtra(intent)
        addOnNewIntentListener { applyTabExtra(it) }
        setContent {
            val scheme = lightColorScheme(
                primary = Brand.Green, onPrimary = Color.White,
                background = Brand.Green, surface = Brand.Cream, onSurface = Brand.Charcoal,
            )
            MaterialTheme(colorScheme = scheme) {
                val state by vm.state.collectAsState()
                Screen(state)
            }
        }
    }

    private fun applyTabExtra(i: Intent?) {
        val tab = i?.getIntExtra(EXTRA_TAB, -1) ?: -1
        if (tab >= 0) vm.setTab(tab)
        if (i?.getBooleanExtra(EXTRA_AFTER_FLASH, false) == true) vm.setPostFlash(true)
        // Retour après un flash réussi : l'image décompressée n'est plus nécessaire
        if (tab == TAB_AFTER) vm.cleanCache(all = true)
    }

    /** Passe l'image décompressée au flux d'écriture EtchDroid (MainActivity gère ACTION_VIEW). */
    private fun launchFlash(image: PreparedImage, s: UiState) {
        vm.patchThen(image) { startFlash(image, s) }
    }

    private fun startFlash(image: PreparedImage, s: UiState) {
        // Mise à jour : le moteur d'écriture ne touche que la partie système, après avoir contrôlé la carte
        val h = s.handheld
        if (s.mode == InstallMode.UPDATE_CARD && h != null) {
            UpdateRegistry.arm(UpdateJob(image.file.name, UpdatePlanner.skipFor(h.brickLayout), h.bootLabel))
        } else {
            UpdateRegistry.clear()
        }
        ZyperOptions.verifyAfterWrite = s.verify
        CardHold.release()
        val uri = if (image.xz != null) {
            // .xz : début de l'image en clair + reste décompressé à la volée
            ImageProvider.serve(this, ImageProvider.Served(image.xz, image.file, image.file.length(), image.totalSize, image.file.name))
        } else {
            FileProvider.getUriForFile(this, packageName + ZyperConfig.FILE_PROVIDER_SUFFIX, image.file)
        }
        val intent = Intent(Intent.ACTION_VIEW)
            .setClass(this, MainActivity::class.java)
            .setData(uri)
            .addFlags(Intent.FLAG_GRANT_READ_URI_PERMISSION)
        startActivity(intent)
    }

    // ------------------------------------------------------------------------------------------

    @Composable
    private fun Screen(s: UiState) {
        val scroll = rememberScrollState()
        var open by rememberSaveable { mutableStateOf(false) }
        // Retour après un flash : la section « Après le flashage » s'ouvre et l'écran défile jusqu'à elle
        LaunchedEffect(s.tab, s.postFlash) {
            // Ouverture seulement si une étape reste à faire (fichiers fermés non injectés) ; sinon écran principal
            if (s.tab == TAB_AFTER && s.postFlash) {
                open = true
                delay(250)
                scroll.animateScrollTo(scroll.maxValue)
            }
        }
        // Injection des fichiers fermés échouée : on déplie la section de secours
        val injectFailed = s.prepared != null && !s.closedInjected && !s.fetching && !s.closedBusy &&
            (s.cardConsole ?: s.handheld)?.needsClosedFiles == true && s.error != null
        LaunchedEffect(injectFailed) { if (injectFailed) open = true }
        // Ouvrir la carte depuis Android (partition à choisir) demande que le lecteur ne soit plus réservé
        LaunchedEffect(open) { if (open) CardHold.release() }
        Box(
            Modifier
                .fillMaxSize()
                .background(Brush.verticalGradient(listOf(Brand.Green, Brand.GreenDeep)))
        ) {
            Column(Modifier.fillMaxSize().systemBarsPadding()) {
                // Logo sur fond crème fixe : le texte du logo est gris foncé
                Image(
                    painter = painterResource(R.drawable.zyper_lockup),
                    contentDescription = "ZyperOS",
                    contentScale = ContentScale.Fit,
                    modifier = Modifier
                        .padding(start = 16.dp, end = 16.dp, top = 12.dp)
                        .fillMaxWidth()
                        .background(Brand.Cream, RoundedCornerShape(24.dp))
                        .padding(horizontal = 16.dp, vertical = 10.dp)
                        .height(52.dp)
                )
                Column(
                    Modifier
                        .fillMaxSize()
                        .verticalScroll(scroll)
                        .padding(horizontal = 16.dp, vertical = 8.dp),
                    verticalArrangement = Arrangement.spacedBy(14.dp),
                ) {
                    InstallTab(s)
                    AfterSection(s, open) { open = !open }

                    s.error?.let {
                        Text(
                            it,
                            color = Brand.Error,
                            style = MaterialTheme.typography.bodyMedium,
                            modifier = Modifier
                                .fillMaxWidth()
                                .background(Brand.ErrorBg, RoundedCornerShape(20.dp))
                                .padding(16.dp)
                        )
                    }
                    Text(
                        stringResource(R.string.zy_credit),
                        style = MaterialTheme.typography.bodySmall,
                        color = Brand.Cream.copy(alpha = 0.8f),
                        textAlign = TextAlign.Center,
                        modifier = Modifier.fillMaxWidth().padding(vertical = 8.dp)
                    )
                }
            }
        }
    }

    // ----------------------------- Composants de style ------------------------------------------

    /** En-tête repliable : carte déjà flashée (écran, fichiers fermés Brick / Smart Pro). */
    @Composable
    private fun AfterSection(s: UiState, open: Boolean, onToggle: () -> Unit) {
        Row(
            Modifier
                .fillMaxWidth()
                .clip(RoundedCornerShape(12.dp))
                .clickable(onClick = onToggle)
                .heightIn(min = 44.dp),
            horizontalArrangement = Arrangement.Center,
            verticalAlignment = Alignment.CenterVertically
        ) {
            Text(
                stringResource(R.string.zy_already_flashed), color = Brand.Cream,
                fontWeight = FontWeight.SemiBold, fontSize = 15.sp,
                textDecoration = androidx.compose.ui.text.style.TextDecoration.Underline
            )
            Spacer(Modifier.width(6.dp))
            Icon(
                if (open) Icons.Filled.KeyboardArrowUp else Icons.Filled.KeyboardArrowDown,
                null, tint = Brand.Cream, modifier = Modifier.size(22.dp)
            )
        }
        if (open) ScreenTab(s)
    }

    @Composable
    private fun StepCard(number: Int?, title: String, content: @Composable () -> Unit) {
        Column(
            Modifier
                .fillMaxWidth()
                .background(Brand.Cream, RoundedCornerShape(24.dp))
                .padding(18.dp),
            verticalArrangement = Arrangement.spacedBy(10.dp)
        ) {
            Row(verticalAlignment = Alignment.CenterVertically) {
                if (number != null) {
                    Box(
                        Modifier.size(28.dp).background(Brand.Rose, CircleShape),
                        contentAlignment = Alignment.Center
                    ) {
                        Text("$number", color = Color.White, fontWeight = FontWeight.Bold, fontSize = 14.sp)
                    }
                    Spacer(Modifier.width(10.dp))
                }
                Text(
                    title, color = Brand.Green, fontWeight = FontWeight.Bold,
                    style = MaterialTheme.typography.titleMedium
                )
            }
            content()
        }
    }

    /** Bouton principal : pilule dégradée verte, texte blanc. */
    @Composable
    private fun PrimaryButton(text: String, icon: ImageVector, enabled: Boolean = true, onClick: () -> Unit) {
        Row(
            Modifier
                .fillMaxWidth()
                .alpha(if (enabled) 1f else 0.4f)
                .clip(CircleShape)
                .background(Brush.horizontalGradient(listOf(Brand.GreenLight, Brand.Green)), CircleShape)
                .clickable(enabled = enabled, onClick = onClick)
                .heightIn(min = 52.dp)
                .padding(horizontal = 20.dp),
            horizontalArrangement = Arrangement.Center,
            verticalAlignment = Alignment.CenterVertically
        ) {
            Icon(icon, null, tint = Color.White, modifier = Modifier.size(20.dp))
            Spacer(Modifier.width(8.dp))
            Text(text, color = Color.White, fontWeight = FontWeight.SemiBold, fontSize = 15.sp, textAlign = TextAlign.Center)
        }
    }

    /** Bouton secondaire : pilule à contour vert. */
    @Composable
    private fun SecondaryButton(text: String, icon: ImageVector, enabled: Boolean = true, onClick: () -> Unit) {
        Row(
            Modifier
                .fillMaxWidth()
                .alpha(if (enabled) 1f else 0.4f)
                .clip(CircleShape)
                .border(BorderStroke(2.dp, Brand.Green), CircleShape)
                .clickable(enabled = enabled, onClick = onClick)
                .heightIn(min = 50.dp)
                .padding(horizontal = 20.dp),
            horizontalArrangement = Arrangement.Center,
            verticalAlignment = Alignment.CenterVertically
        ) {
            Icon(icon, null, tint = Brand.Green, modifier = Modifier.size(20.dp))
            Spacer(Modifier.width(8.dp))
            Text(text, color = Brand.Green, fontWeight = FontWeight.SemiBold, fontSize = 15.sp, textAlign = TextAlign.Center)
        }
    }

    /** Carte sélectionnable (remplace les boutons radio). */
    @Composable
    private fun ChoiceCard(
        selected: Boolean,
        title: String,
        subtitle: String? = null,
        enabled: Boolean = true,
        onClick: () -> Unit,
    ) {
        Row(
            Modifier
                .fillMaxWidth()
                .alpha(if (enabled) 1f else 0.5f)
                .clip(RoundedCornerShape(18.dp))
                .background(if (selected) Color.White else Brand.CreamDark.copy(alpha = 0.55f))
                .border(
                    BorderStroke(if (selected) 2.dp else 1.dp, if (selected) Brand.Green else Brand.CreamDark),
                    RoundedCornerShape(18.dp)
                )
                .clickable(enabled = enabled, onClick = onClick)
                .padding(horizontal = 14.dp, vertical = 12.dp),
            verticalAlignment = Alignment.CenterVertically
        ) {
            Column(Modifier.weight(1f)) {
                Text(title, color = Brand.Charcoal, fontWeight = FontWeight.SemiBold, style = MaterialTheme.typography.bodyLarge)
                if (subtitle != null) {
                    Text(subtitle, color = Brand.Gray, style = MaterialTheme.typography.bodySmall)
                }
            }
            if (selected) {
                Spacer(Modifier.width(8.dp))
                Icon(Icons.Filled.CheckCircle, null, tint = Brand.Green, modifier = Modifier.size(24.dp))
            }
        }
    }

    @Composable
    private fun Body(text: String) =
        Text(text, color = Brand.Charcoal, style = MaterialTheme.typography.bodyMedium)

    @Composable
    private fun Hint(text: String) =
        Text(text, color = Brand.Gray, style = MaterialTheme.typography.bodySmall)

    @Composable
    private fun SectionTitle(text: String) =
        Text(text, color = Brand.Green, fontWeight = FontWeight.Bold, style = MaterialTheme.typography.titleSmall)

    @Composable
    private fun Progress(done: Long, total: Long) {
        if (total > 0) {
            LinearProgressIndicator(
                progress = { (done.toFloat() / total).coerceIn(0f, 1f) },
                modifier = Modifier.fillMaxWidth().height(8.dp).clip(CircleShape),
                color = Brand.Green, trackColor = Brand.CreamDark,
            )
        } else {
            LinearProgressIndicator(
                modifier = Modifier.fillMaxWidth().height(8.dp).clip(CircleShape),
                color = Brand.Green, trackColor = Brand.CreamDark,
            )
        }
    }

    // ------------------------------- Onglet « Installer » ---------------------------------------

    @Composable
    private fun InstallTab(s: UiState) {
        val busy = s.stage != null || s.fetching || s.closedBusy
        // Un seul appui : l'image prête, on enchaîne directement sur le choix de la carte
        LaunchedEffect(s.autoLaunch, s.prepared) {
            val p = s.prepared
            if (s.autoLaunch && p != null) {
                vm.consumeAutoLaunch()
                launchFlash(p, s)
            }
        }
        Text(
            stringResource(R.string.zy_intro),
            style = MaterialTheme.typography.bodyMedium,
            color = Brand.Cream
        )

        // 1. Console
        StepCard(1, stringResource(R.string.zy_step_handheld)) {
            Handheld.entries.forEach { h ->
                ChoiceCard(
                    selected = s.handheld == h,
                    title = h.displayName,
                    subtitle = if (h.needsClosedFiles) stringResource(R.string.zy_desktop_only) else null,
                    enabled = !busy,
                ) { vm.selectHandheld(h) }
            }
        }

        // 2. Action
        StepCard(2, stringResource(R.string.zy_step_action)) {
            ModeCard(s, InstallMode.ERASE_INSTALL, R.string.zy_mode_erase, R.string.zy_mode_erase_desc, !busy)
            ModeCard(s, InstallMode.UPDATE_CARD, R.string.zy_mode_update, R.string.zy_mode_update_desc, !busy)
            ModeCard(s, InstallMode.IMAGE_FILE, R.string.zy_mode_image, R.string.zy_mode_image_desc, !busy)
        }

        // Écran de la R36S : à choisir AVANT le téléchargement, il est écrit dans l'image avant le flash
        if (s.handheld == Handheld.R36S) {
            StepCard(null, stringResource(R.string.zy_board_title)) {
                Hint(stringResource(R.string.zy_board_hint))
                ChoiceCard(s.preBoard == null, stringResource(R.string.zy_board_not_sure)) { vm.selectPreBoard(null) }
                R36sBoards.all.forEach { b ->
                    ChoiceCard(s.preBoard?.id == b.id, b.name, "panel-${b.panel}") { vm.selectPreBoard(b) }
                }
            }
        }

        // 3. Image
        StepCard(3, stringResource(R.string.zy_step_image)) {
            Row(verticalAlignment = Alignment.CenterVertically) {
                Text(
                    stringResource(R.string.zy_verify_option), color = Brand.Charcoal,
                    style = MaterialTheme.typography.bodyMedium, modifier = Modifier.weight(1f)
                )
                Spacer(Modifier.width(8.dp))
                Switch(checked = s.verify, onCheckedChange = { vm.setVerify(it) }, enabled = !busy)
            }
            when (s.mode) {
                InstallMode.ERASE_INSTALL, InstallMode.UPDATE_CARD -> PrimaryButton(
                    stringResource(if (s.fetching) R.string.zy_btn_searching else R.string.zy_btn_download_write),
                    Icons.Filled.Download,
                    enabled = s.handheld != null && !busy
                ) { vm.downloadAndPrepare(autoLaunch = true) }

                InstallMode.IMAGE_FILE -> SecondaryButton(
                    stringResource(R.string.zy_btn_pick_image), Icons.Filled.Image, enabled = !busy
                ) { pickImage.launch(arrayOf("*/*")) }

                else -> Hint(stringResource(R.string.zy_choose_action))
            }

            s.stage?.let { stage ->
                val label = stringResource(
                    when (stage) {
                        Stage.DOWNLOAD -> R.string.zy_stage_download
                        Stage.VERIFY -> R.string.zy_stage_verify
                        Stage.EXTRACT -> R.string.zy_stage_extract
                    }
                )
                Body(label)
                Progress(s.done, s.total)
            }
            if (s.fetching) Progress(0, -1)
            if (s.closedBusy) {
                Body(stringResource(R.string.zy_closed_progress, s.closedDone, s.closedTotal))
                Progress(s.closedDone.toLong(), s.closedTotal.toLong())
            }

            s.prepared?.let { p ->
                val check = stringResource(if (p.verified) R.string.zy_sha_ok else R.string.zy_sha_no)
                Row(verticalAlignment = Alignment.Top) {
                    Icon(Icons.Filled.Check, null, tint = Brand.Green, modifier = Modifier.size(20.dp))
                    Spacer(Modifier.width(8.dp))
                    Body(
                        stringResource(R.string.zy_prepared, p.file.name, p.totalSize / (1024 * 1024), check, p.origin)
                    )
                }
                // Image déjà prête (écriture annulée ou échouée) : on peut relancer sans retélécharger
                val updating = s.mode == InstallMode.UPDATE_CARD
                SecondaryButton(
                    stringResource(if (updating) R.string.zy_btn_update else R.string.zy_btn_write),
                    if (updating) Icons.Filled.Update else Icons.Filled.PlayArrow,
                    enabled = !busy
                ) { launchFlash(p, s) }
            }
        }
    }

    @Composable
    private fun ModeCard(s: UiState, mode: InstallMode, titleRes: Int, descRes: Int, enabled: Boolean) {
        ChoiceCard(
            selected = s.mode == mode,
            title = stringResource(titleRes),
            subtitle = stringResource(descRes),
            enabled = enabled,
        ) { vm.selectMode(mode) }
    }

    // ------------------------------- Onglet « Après le flashage » -------------------------------

    @Composable
    private fun ScreenTab(s: UiState) {
        // Confirmation avant d'écrire panel / DTB sur la carte : "panel" ou "dtb" + nom choisi
        var pending by remember { mutableStateOf<Pair<String, String>?>(null) }
        pending?.let { (kind, name) ->
            val titleRes = when (kind) {
                "dtb" -> R.string.zy_btn_use_dtb
                "patch" -> R.string.zy_btn_apply_patch
                "closed" -> R.string.zy_btn_closed
                else -> R.string.zy_btn_use_panel
            }
            val msgRes = when (kind) {
                "dtb" -> R.string.zy_confirm_dtb
                "patch" -> R.string.zy_confirm_patch
                "closed" -> R.string.zy_confirm_closed
                else -> R.string.zy_confirm_panel
            }
            AlertDialog(
                onDismissRequest = { pending = null },
                title = { Text(stringResource(titleRes)) },
                text = { Text(stringResource(msgRes, name)) },
                confirmButton = {
                    TextButton(onClick = {
                        when (kind) {
                            "dtb" -> vm.applyDtb()
                            "patch" -> vm.applyPatch()
                            "closed" -> vm.addClosedFiles()
                            else -> vm.applyPanel()
                        }
                        pending = null
                    }) { Text(stringResource(android.R.string.ok)) }
                },
                dismissButton = {
                    TextButton(onClick = { pending = null }) { Text(stringResource(android.R.string.cancel)) }
                },
            )
        }
        // Juste après un flash Brick / Smart Pro : rappel de rebrancher le lecteur, puis ajout des fichiers fermés en une étape
        val trimuiFlash = s.postFlash && (s.cardConsole ?: s.handheld)?.needsClosedFiles == true
        if (trimuiFlash && s.bootTree == null) {
            Text(
                stringResource(R.string.zy_replug_hint),
                color = Brand.Green, fontWeight = FontWeight.SemiBold,
                style = MaterialTheme.typography.bodyMedium,
                modifier = Modifier
                    .fillMaxWidth()
                    .background(Brand.Cream, RoundedCornerShape(20.dp))
                    .border(BorderStroke(2.dp, Brand.Rose), RoundedCornerShape(20.dp))
                    .padding(16.dp)
            )
        }

        // Console de la carte : décide si la section « fichiers propriétaires » est utile (Brick / Smart Pro seulement)
        val card = s.cardConsole ?: s.handheld
        val scanned = s.bootTree != null && !s.scanning
        val recognized = s.cardDetected || s.notTrimui
        // Partition choisie mais non reconnue : on demande la console. Reconnue (ou pas encore choisie) : on masque.
        if (scanned && !recognized) {
            StepCard(null, stringResource(R.string.zy_step_handheld)) {
                Handheld.entries.forEach { h ->
                    ChoiceCard(card == h, h.displayName) { vm.selectCardConsole(h) }
                }
            }
        }

        StepCard(null, stringResource(R.string.zy_screen_title)) {
            Body(stringResource(R.string.zy_screen_intro))
            SecondaryButton(stringResource(R.string.zy_btn_pick_boot), Icons.Filled.Folder) {
                pickBootTree.launch(null)
            }
            s.bootTree?.let { Hint(stringResource(R.string.zy_chosen_folder, it.toString())) }
            if (s.scanning) {
                Hint(stringResource(R.string.zy_scanning))
                Progress(0, -1)
            }
        }

        // --- Panel : zy_panel= dans r36s-boot.txt -> overlays/panel-<nom>.dtbo ---
        if (s.panels.isNotEmpty()) {
            StepCard(null, stringResource(R.string.zy_board_title)) {
                Hint(stringResource(R.string.zy_board_hint))
                ChoiceCard(s.boardId == "", stringResource(R.string.zy_board_not_sure)) { vm.selectBoard(null) }
                R36sBoards.all.forEach { b ->
                    ChoiceCard(s.boardId == b.id, b.name, "panel-${b.panel}") { vm.selectBoard(b) }
                }
            }
            StepCard(null, stringResource(R.string.zy_panel_title)) {
                val current = s.currentPanel ?: stringResource(R.string.zy_panel_default, ZyperConfig.PANEL_DEFAULT)
                Hint(stringResource(R.string.zy_panel_current, current))
                s.panels.forEach { name ->
                    ChoiceCard(s.selectedPanel == name, "panel-$name") { vm.selectPanel(name) }
                }
                PrimaryButton(
                    stringResource(R.string.zy_btn_use_panel), Icons.Filled.Check,
                    enabled = s.selectedPanel != null && !s.patching
                ) { pending = "panel" to (s.selectedPanel ?: "") }
            }
        }

        // --- Device tree : zy_dtb= (avancé ; par défaut celui de ZyperOS) ---
        if (s.dtbNames.isNotEmpty()) {
            StepCard(null, stringResource(R.string.zy_dtb_title)) {
                val current = s.currentDtb ?: stringResource(R.string.zy_dtb_default)
                Hint(stringResource(R.string.zy_dtb_current, current))
                s.dtbNames.forEach { name ->
                    ChoiceCard(s.selectedDtb == name, name) { vm.selectDtb(name) }
                }
                PrimaryButton(
                    stringResource(R.string.zy_btn_use_dtb), Icons.Filled.Check,
                    enabled = s.selectedDtb != null && !s.patching
                ) { pending = "dtb" to (s.selectedDtb ?: "") }
            }
        }

        // --- Fichiers propriétaires : uniquement pour les TrimUI (Brick / Smart Pro) ---
        // Visibles seulement si la carte est un Brick / Smart Pro (reconnu ou choisi à la main).
        val showClosed = scanned && !s.notTrimui && card?.needsClosedFiles == true
        // Après un flash TrimUI : la fenêtre de confirmation des fichiers fermés s'ouvre toute seule, un seul OK suffit
        LaunchedEffect(s.postFlash, scanned, showClosed, s.closedBusy) {
            if (s.postFlash && scanned && showClosed && !s.closedBusy && pending == null) {
                pending = "closed" to s.closedDevice.displayName
                vm.setPostFlash(false)
            }
        }
        if (showClosed) {
            StepCard(null, stringResource(R.string.zy_closed_title)) {
                Hint(stringResource(R.string.zy_closed_intro))
                Handheld.entries.filter { it.needsClosedFiles }.forEach { h ->
                    ChoiceCard(s.closedDevice == h, h.displayName, enabled = !s.closedBusy) {
                        vm.selectClosedDevice(h)
                    }
                }
                PrimaryButton(
                    stringResource(R.string.zy_btn_closed), Icons.Filled.Download,
                    enabled = s.bootTree != null && !s.closedBusy
                ) { pending = "closed" to s.closedDevice.displayName }
                if (s.closedBusy) {
                    Hint(stringResource(R.string.zy_closed_progress, s.closedDone, s.closedTotal))
                    Progress(s.closedDone.toLong(), s.closedTotal.toLong())
                }
            }
        }

        // --- Profils avancés (assets/patch_profiles.json) ---
        if (s.profiles.isNotEmpty()) {
            StepCard(null, stringResource(R.string.zy_profiles_title)) {
                s.profiles.forEach { p ->
                    ChoiceCard(s.selectedProfileId == p.id, p.label) { vm.selectProfile(p.id) }
                }
                PrimaryButton(
                    stringResource(if (s.patching) R.string.zy_patching else R.string.zy_btn_apply_patch),
                    Icons.Filled.Check,
                    enabled = s.bootTree != null && s.selectedProfileId != null && !s.patching
                ) { pending = "patch" to (s.profiles.firstOrNull { it.id == s.selectedProfileId }?.label ?: "") }
            }
        }

        if (s.patchLog.isNotEmpty()) {
            StepCard(null, "✔") {
                s.patchLog.forEach { Hint(it) }
            }
        }
    }

    companion object {
        const val EXTRA_TAB = "zyper.tab"
        const val TAB_INSTALL = 0
        const val TAB_AFTER = 1
        const val EXTRA_AFTER_FLASH = "zyper.afterflash"

        /** Ouvre l'écran d'accueil, éventuellement sur un onglet précis (retour depuis l'écriture). */
        fun intent(ctx: Context, tab: Int? = null, afterFlash: Boolean = false): Intent =
            Intent(ctx, ZyperHomeActivity::class.java).apply {
                flags = Intent.FLAG_ACTIVITY_NEW_TASK or Intent.FLAG_ACTIVITY_CLEAR_TOP or Intent.FLAG_ACTIVITY_SINGLE_TOP
                if (tab != null) putExtra(EXTRA_TAB, tab)
                if (afterFlash) putExtra(EXTRA_AFTER_FLASH, true)
            }
    }
}
