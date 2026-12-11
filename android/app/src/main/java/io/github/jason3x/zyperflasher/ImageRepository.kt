package io.github.jason3x.zyperflasher

import android.content.Context
import android.net.Uri
import android.provider.OpenableColumns
import eu.depau.etchdroid.R
import kotlinx.coroutines.Dispatchers
import kotlinx.coroutines.withContext
import org.json.JSONObject
import org.tukaani.xz.XZInputStream
import java.io.BufferedInputStream
import java.io.File
import java.io.FileInputStream
import java.io.FileOutputStream
import java.io.FilterInputStream
import java.io.IOException
import java.io.InputStream
import java.net.HttpURLConnection
import java.net.URL
import java.security.DigestInputStream
import java.security.MessageDigest
import java.util.zip.GZIPInputStream

data class ReleaseAsset(val name: String, val url: String, val size: Long)

data class ReleaseInfo(val tag: String, val assets: List<ReleaseAsset>) {
    /** Image de la console : ZyperOS-v<version>-<id>.img.xz (ex. ZyperOS-v1.1.1-r36s.img.xz). */
    fun imageFor(handheld: Handheld): ReleaseAsset? {
        val re = Regex("ZyperOS-v[^/]*-" + Regex.escape(handheld.id) + "\\.img\\.xz")
        return assets.firstOrNull { re.matches(it.name) }
    }

    val checksums: ReleaseAsset?
        get() = assets.firstOrNull { it.name == ZyperConfig.CHECKSUM_ASSET }
}

/** [verified] : true = SHA-256 OK, false = n'a pas pu être vérifié (pas de SHA256SUMS / fichier local). */
/**
 * [file] : l'image prête à écrire, ou, pour une image .xz, son DÉBUT en clair (partition de démarrage)
 * pendant que [xz] garde l'archive : le reste est décompressé à la volée à l'écriture ([ImageProvider]).
 * [totalSize] : taille de l'image complète décompressée.
 */
data class PreparedImage(val file: File, val verified: Boolean, val origin: String, val xz: File? = null, val totalSize: Long = file.length())

enum class Stage { DOWNLOAD, VERIFY, EXTRACT }

typealias ProgressCallback = (Stage, Long, Long) -> Unit

private class CountingInputStream(input: InputStream) : FilterInputStream(input) {
    @Volatile
    var count = 0L
        private set

    override fun read(): Int = super.read().also { if (it >= 0) count++ }
    override fun read(b: ByteArray, off: Int, len: Int): Int =
        super.read(b, off, len).also { if (it > 0) count += it }
}

object ImageRepository {
    private const val BUF = 1 shl 20

    /** Petit fichier en mémoire (manifestes, fichiers propriétaires) ; refuse au-delà de [maxBytes]. */
    fun fetchBytes(url: String, maxBytes: Long): ByteArray {
        val conn = open(url)
        try {
            if (conn.responseCode != 200) throw IOException("HTTP ${conn.responseCode}: $url")
            val out = java.io.ByteArrayOutputStream()
            conn.inputStream.use { input ->
                val buf = ByteArray(1 shl 16)
                var total = 0L
                while (true) {
                    val n = input.read(buf)
                    if (n < 0) break
                    total += n
                    if (total > maxBytes) throw IOException("File too large: $url")
                    out.write(buf, 0, n)
                }
            }
            return out.toByteArray()
        } finally {
            conn.disconnect()
        }
    }

    private fun open(url: String): HttpURLConnection =
        (URL(url).openConnection() as HttpURLConnection).apply {
            connectTimeout = 15_000
            readTimeout = 30_000
            instanceFollowRedirects = true
            setRequestProperty("User-Agent", "ZyperFlasher")
        }

    private fun workDir(context: Context) = File(context.cacheDir, "zyper")
    fun imagesDir(context: Context) = File(workDir(context), "images")

    /**
     * Vide le cache de l'appli (images décompressées et téléchargements partiels).
     * [olderThanMs] = 0 : tout supprimer. Sinon, seulement les fichiers plus anciens que ce délai,
     * pour ne jamais toucher à une image en cours d'écriture.
     */
    fun purgeCache(context: Context, olderThanMs: Long = 0L) {
        val limit = System.currentTimeMillis() - olderThanMs
        workDir(context).walkBottomUp().forEach { f ->
            if (f == workDir(context)) return@forEach
            if (f.isFile && (olderThanMs == 0L || f.lastModified() < limit)) f.delete()
            else if (f.isDirectory && f.listFiles().isNullOrEmpty()) f.delete()
        }
    }

    private fun cleanWorkDir(context: Context) {
        workDir(context).deleteRecursively()
        imagesDir(context).mkdirs()
        File(workDir(context), "dl").mkdirs()
    }

    suspend fun fetchLatestRelease(context: Context): ReleaseInfo = withContext(Dispatchers.IO) {
        val conn = open(
            "https://api.github.com/repos/${ZyperConfig.RELEASES_OWNER}/" +
                    "${ZyperConfig.RELEASES_REPO}/releases/latest"
        )
        conn.setRequestProperty("Accept", "application/vnd.github+json")
        try {
            if (conn.responseCode != 200) throw IOException(context.getString(R.string.zy_err_github_http, conn.responseCode))
            val json = JSONObject(conn.inputStream.bufferedReader().use { it.readText() })
            val arr = json.getJSONArray("assets")
            val assets = List(arr.length()) { i ->
                val a = arr.getJSONObject(i)
                ReleaseAsset(a.getString("name"), a.getString("browser_download_url"), a.getLong("size"))
            }
            ReleaseInfo(json.optString("tag_name", "?"), assets)
        } finally {
            conn.disconnect()
        }
    }

    /** Télécharge → vérifie le SHA-256 (si SHA256SUMS dispo) → décompresse. */
    suspend fun prepareFromRelease(
        context: Context,
        asset: ReleaseAsset,
        checksums: ReleaseAsset?,
        progress: ProgressCallback,
        nameSuffix: String = "",
    ): PreparedImage = withContext(Dispatchers.IO) {
        cleanWorkDir(context)

        // Somme attendue, lue AVANT le téléchargement : elle sert à vérifier le flux au fil de l'eau
        val expected: String? = checksums?.let { c ->
            val text = open(c.url).let { conn ->
                try {
                    conn.inputStream.bufferedReader().use { it.readText() }
                } finally {
                    conn.disconnect()
                }
            }
            parseSums(text, asset.name)
        }

        if (asset.name.endsWith(".xz", ignoreCase = true)) {
            // Le .xz est téléchargé et vérifié, mais PAS décompressé sur le téléphone : seul le début de
            // l'image (partition de démarrage, ~70-85 Mo) est mis en clair pour y écrire la dalle et les
            // fichiers fermés. Le reste est décompressé à la volée pendant l'écriture (ImageProvider).
            val xz = File(File(workDir(context), "dl"), safeName(asset.name))
            download(context, asset.url, xz, asset.size, progress)
            if (expected != null) {
                val actual = sha256(xz, progress)
                if (!actual.equals(expected, ignoreCase = true)) {
                    xz.delete()
                    throw IOException(context.getString(R.string.zy_err_checksum, asset.name))
                }
            }
            val head = File(imagesDir(context), outputName(asset.name, nameSuffix))
            val total = try {
                extractHead(xz, head, progress)
            } catch (e: IOException) {
                head.delete()
                throw IOException(context.getString(R.string.zy_err_extract, e.message ?: ""), e)
            }
            return@withContext PreparedImage(
                head, expected != null,
                context.getString(R.string.zy_origin_release, ZyperConfig.RELEASES_REPO, asset.name),
                xz = xz, totalSize = total
            )
        }

        val archive = File(File(workDir(context), "dl"), safeName(asset.name))
        download(context, asset.url, archive, asset.size, progress)
        var verified = false
        if (expected != null) {
            val actual = sha256(archive, progress)
            if (!actual.equals(expected, ignoreCase = true)) {
                archive.delete()
                throw IOException(context.getString(R.string.zy_err_checksum, asset.name))
            }
            verified = true
        }
        val out = File(imagesDir(context), outputName(asset.name, nameSuffix))
        FileInputStream(archive).use { extract(context, it, asset.name, archive.length(), out, progress) }
        archive.delete()
        PreparedImage(out, verified, context.getString(R.string.zy_origin_release, ZyperConfig.RELEASES_REPO, asset.name))
    }

    /**
     * Met en clair le début de l'image du .xz [xz] dans [head] : jusqu'à la fin de la première partition
     * (MBR ou GPT). Renvoie la taille de l'image complète, lue dans l'index du .xz.
     */
    private fun extractHead(xz: File, head: File, progress: ProgressCallback): Long {
        val total = org.tukaani.xz.SeekableXZInputStream(org.tukaani.xz.SeekableFileInputStream(xz)).use { it.length() }
        head.parentFile?.mkdirs()
        XZInputStream(BufferedInputStream(FileInputStream(xz), 1 shl 16)).use { input ->
            val first = ByteArray(128 * 1024)
            var got = 0
            while (got < first.size) {
                val n = input.read(first, got, first.size - got)
                if (n < 0) throw IOException("The image is too short")
                got += n
            }
            val end = try { ImageBootEditor.firstPartitionEnd(first) } catch (e: IOException) { throw IOException(e.message, e) }
            if (end < first.size || end > 512L * 1024 * 1024 || end > total) throw IOException("Unexpected boot partition size ($end)")
            FileOutputStream(head).use { out ->
                out.write(first)
                var left = end - first.size
                val buf = ByteArray(BUF)
                while (left > 0) {
                    val n = input.read(buf, 0, minOf(buf.size.toLong(), left).toInt())
                    if (n < 0) throw IOException("The image is too short")
                    out.write(buf, 0, n)
                    left -= n
                    progress(Stage.EXTRACT, end - left, end)
                }
                out.fd.sync()
            }
        }
        return total
    }

    /**
     * Téléchargement + SHA-256 + décompression xz en un seul passage.
     * Le hash porte sur le flux compressé tel qu'il arrive ; le fichier image n'est mis en place
     * (renommé) qu'une fois la somme vérifiée.
     */
    private fun downloadAndExtractXz(
        context: Context, asset: ReleaseAsset, expectedSha: String?, dest: File, progress: ProgressCallback,
    ) {
        val conn = open(asset.url)
        dest.parentFile?.mkdirs()
        val tmp = File(dest.parentFile, dest.name + ".part")
        try {
            if (conn.responseCode != 200) throw IOException(context.getString(R.string.zy_err_download_http, conn.responseCode))
            val total = if (asset.size > 0) asset.size else conn.contentLengthLong
            val md = MessageDigest.getInstance("SHA-256")
            val counting = CountingInputStream(DigestInputStream(conn.inputStream, md))
            try {
                XZInputStream(BufferedInputStream(counting, 1 shl 16)).use { input ->
                    FileOutputStream(tmp).use { out ->
                        val buf = ByteArray(BUF)
                        while (true) {
                            val n = input.read(buf)
                            if (n < 0) break
                            out.write(buf, 0, n)
                            progress(Stage.DOWNLOAD, counting.count, total)
                        }
                        // Octets éventuels après la fin du flux xz : à lire aussi pour que le hash soit complet
                        while (counting.read(buf) >= 0) { /* drain */ }
                        out.fd.sync()
                    }
                }
            } catch (e: IOException) {
                throw IOException(context.getString(R.string.zy_err_extract, e.message ?: ""), e)
            }
            if (expectedSha != null) {
                val actual = md.digest().joinToString("") { "%02x".format(it) }
                if (!actual.equals(expectedSha, ignoreCase = true)) {
                    throw IOException(context.getString(R.string.zy_err_checksum, asset.name))
                }
            }
            if (dest.exists()) dest.delete()
            if (!tmp.renameTo(dest)) throw IOException(context.getString(R.string.zy_err_finalize, dest.name))
        } catch (e: Exception) {
            tmp.delete()
            throw e
        } finally {
            conn.disconnect()
        }
    }

    /** Fichier choisi par l'utilisateur (.img / .img.xz / .img.gz). */
    suspend fun prepareFromUri(
        context: Context,
        uri: Uri,
        progress: ProgressCallback,
    ): PreparedImage = withContext(Dispatchers.IO) {
        cleanWorkDir(context)
        var name = "image.img"
        var size = -1L
        context.contentResolver.query(uri, null, null, null, null)?.use { c ->
            if (c.moveToFirst()) {
                val n = c.getColumnIndex(OpenableColumns.DISPLAY_NAME)
                val s = c.getColumnIndex(OpenableColumns.SIZE)
                if (n >= 0) name = c.getString(n) ?: name
                if (s >= 0 && !c.isNull(s)) size = c.getLong(s)
            }
        }
        val out = File(imagesDir(context), outputName(name, ""))
        val input = context.contentResolver.openInputStream(uri)
            ?: throw IOException(context.getString(R.string.zy_err_open_file))
        input.use { extract(context, it, name, size, out, progress) }
        PreparedImage(out, false, context.getString(R.string.zy_origin_local, name))
    }

    private fun download(context: Context, url: String, dest: File, expected: Long, progress: ProgressCallback) {
        val conn = open(url)
        try {
            if (conn.responseCode != 200) throw IOException(context.getString(R.string.zy_err_download_http, conn.responseCode))
            val total = if (expected > 0) expected else conn.contentLengthLong
            dest.parentFile?.mkdirs()
            conn.inputStream.use { input ->
                FileOutputStream(dest).use { out ->
                    val buf = ByteArray(BUF)
                    var done = 0L
                    while (true) {
                        val n = input.read(buf)
                        if (n < 0) break
                        out.write(buf, 0, n)
                        done += n
                        progress(Stage.DOWNLOAD, done, total)
                    }
                }
            }
        } finally {
            conn.disconnect()
        }
    }

    private fun sha256(file: File, progress: ProgressCallback): String {
        val md = MessageDigest.getInstance("SHA-256")
        val total = file.length()
        FileInputStream(file).use { input ->
            val buf = ByteArray(BUF)
            var done = 0L
            while (true) {
                val n = input.read(buf)
                if (n < 0) break
                md.update(buf, 0, n)
                done += n
                progress(Stage.VERIFY, done, total)
            }
        }
        return md.digest().joinToString("") { "%02x".format(it) }
    }

    private fun parseSums(text: String, name: String): String? =
        text.lineSequence().map { it.trim() }.firstNotNullOfOrNull { line ->
            val parts = line.split(Regex("\\s+"), 2)
            if (parts.size == 2 && parts[1].trimStart('*') == name) parts[0] else null
        }

    /** [total] = taille de l'archive source (pour la progression), -1 si inconnue. */
    private fun extract(context: Context, source: InputStream, fileName: String, total: Long, dest: File, progress: ProgressCallback) {
        val counting = CountingInputStream(BufferedInputStream(source, 1 shl 16))
        val decoded: InputStream = when {
            fileName.endsWith(".xz", ignoreCase = true) -> XZInputStream(counting)
            fileName.endsWith(".gz", ignoreCase = true) -> GZIPInputStream(counting, 1 shl 16)
            else -> counting
        }
        dest.parentFile?.mkdirs()
        val tmp = File(dest.parentFile, dest.name + ".part")
        try {
            decoded.use { input ->
                FileOutputStream(tmp).use { out ->
                    val buf = ByteArray(BUF)
                    while (true) {
                        val n = input.read(buf)
                        if (n < 0) break
                        out.write(buf, 0, n)
                        progress(Stage.EXTRACT, counting.count, total)
                    }
                    out.fd.sync()
                }
            }
        } catch (e: IOException) {
            tmp.delete()
            throw IOException(context.getString(R.string.zy_err_extract, e.message ?: ""), e)
        }
        if (dest.exists()) dest.delete()
        if (!tmp.renameTo(dest)) throw IOException(context.getString(R.string.zy_err_finalize, dest.name))
    }

    private fun safeName(name: String) = name.replace(Regex("[^A-Za-z0-9._-]"), "_")

    /** Préfixe « zyper- » : EtchDroid affiche une alerte pour les noms commençant par « win ». */
    private fun outputName(name: String, suffix: String): String {
        var base = safeName(name).removeSuffix(".xz").removeSuffix(".gz").removeSuffix(".img")
        base += suffix
        val withExt = "$base.img"
        return if (withExt.startsWith("zyper", ignoreCase = true)) withExt else "zyper-$withExt"
    }
}
