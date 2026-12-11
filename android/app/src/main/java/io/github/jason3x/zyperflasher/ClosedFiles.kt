package io.github.jason3x.zyperflasher

import android.content.Context
import android.net.Uri
import eu.depau.etchdroid.R
import kotlinx.coroutines.Dispatchers
import kotlinx.coroutines.withContext
import java.io.IOException
import java.security.MessageDigest

/** Une ligne `closed <sha256> <taille> <nom sur la carte> <url>` du manifeste ZyperOS-<console>-system.txt. */
data class ClosedFile(val sha256: String, val size: Long, val name: String, val url: String)

/**
 * Fichiers propriétaires du Brick et du Smart Pro (GPU Imagination, firmware Wi-Fi/BT XRadio) :
 * ZyperOS ne les redistribue pas. Comme ZyperOS Installer, on les télécharge là où ils sont publiés
 * (Creality Sonic Pad SDK, Knulli), on vérifie chaque somme, puis on les met dans closed/
 * sur la partition de démarrage. Tout est téléchargé avant la première écriture.
 */
object ClosedFiles {
    const val FOLDER = "closed"
    private const val MAX_BYTES = 16L shl 20

    suspend fun fetchList(context: Context, handheld: Handheld): List<ClosedFile> = withContext(Dispatchers.IO) {
        val release = ImageRepository.fetchLatestRelease(context)
        val manifest = release.assets.firstOrNull { it.name == "ZyperOS-${handheld.id}-system.txt" }
            ?: throw IOException(context.getString(R.string.zy_err_no_manifest, handheld.displayName))
        val text = String(ImageRepository.fetchBytes(manifest.url, 1L shl 20), Charsets.UTF_8)
        text.lineSequence()
            .map { it.trim() }
            .filter { it.startsWith("closed ") }
            .map { line ->
                val p = line.split(Regex("\\s+"))
                if (p.size < 5) throw IOException("Bad manifest line: $line")
                ClosedFile(p[1], p[2].toLong(), p[3], p[4])
            }
            .toList()
            .also { if (it.isEmpty()) throw IOException(context.getString(R.string.zy_err_no_manifest, handheld.displayName)) }
            .map { f ->
                // Somme, nom sur la carte et URL viennent de la liste embarquée, pas de la release
                val known = pinned(context)[f.name]
                if (known == null || !known.sha256.equals(f.sha256, ignoreCase = true)) {
                    throw IOException(context.getString(R.string.zy_err_closed_unknown, f.name))
                }
                ClosedFile(known.sha256, f.size, f.name, known.url)
            }
    }

    private class Pinned(val sha256: String, val url: String)

    /**
     * La liste de plastron (board/brick/closed-files.txt, aussi celle du Smart Pro) embarquée dans l'appli,
     * comme dans l'installateur officiel : champs `paquet chemin sha256 nom-sur-la-carte url`.
     */
    private fun pinned(context: Context): Map<String, Pinned> =
        context.assets.open("closed-files.txt").bufferedReader().use { reader ->
            reader.lineSequence()
                .map { it.trim() }
                .filter { it.isNotEmpty() && !it.startsWith("#") }
                .mapNotNull { line ->
                    val p = line.split(Regex("\\s+"))
                    if (p.size == 5) p[3] to Pinned(p[2], p[4]) else null
                }
                .toMap()
        }

    private fun sha256(bytes: ByteArray) =
        MessageDigest.getInstance("SHA-256").digest(bytes).joinToString("") { "%02x".format(it) }

    /**
     * Télécharge et vérifie (taille + SHA-256) tous les fichiers fermés de [handheld], sans rien écrire.
     * Résultat : nom sur la carte -> contenu. [progress] reçoit (fait, total).
     */
    suspend fun downloadAll(
        context: Context,
        handheld: Handheld,
        progress: (Int, Int) -> Unit,
    ): Map<String, ByteArray> = withContext(Dispatchers.IO) {
        val files = fetchList(context, handheld)
        val out = LinkedHashMap<String, ByteArray>()
        files.forEachIndexed { i, f ->
            progress(i, files.size)
            val bytes = ImageRepository.fetchBytes(f.url, MAX_BYTES)
            if (bytes.size.toLong() != f.size || !sha256(bytes).equals(f.sha256, ignoreCase = true)) {
                throw IOException(context.getString(R.string.zy_err_closed_check, f.name))
            }
            out[f.name] = bytes
        }
        progress(files.size, files.size)
        out
    }

    /** Retourne le nombre de fichiers écrits. [progress] reçoit (fait, total). */
    suspend fun install(
        context: Context,
        tree: Uri,
        files: List<ClosedFile>,
        progress: (Int, Int) -> Unit,
    ): Int = withContext(Dispatchers.IO) {
        // 1. tout télécharger et vérifier avant d'écrire quoi que ce soit
        val data = files.mapIndexed { i, f ->
            progress(i, files.size)
            val bytes = ImageRepository.fetchBytes(f.url, MAX_BYTES)
            if (bytes.size.toLong() != f.size || !sha256(bytes).equals(f.sha256, ignoreCase = true)) {
                throw IOException(context.getString(R.string.zy_err_closed_check, f.name))
            }
            f to bytes
        }
        // 2. écrire dans closed/
        data.forEachIndexed { i, (f, bytes) ->
            progress(i, files.size)
            BootPatcher.putFile(context, tree, "$FOLDER/${f.name}", bytes)
        }
        progress(files.size, files.size)
        files.size
    }
}
