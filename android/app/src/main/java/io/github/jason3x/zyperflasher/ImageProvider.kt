package io.github.jason3x.zyperflasher

import android.content.ContentProvider
import android.content.ContentValues
import android.content.Context
import android.database.Cursor
import android.database.MatrixCursor
import android.net.Uri
import android.os.ParcelFileDescriptor
import android.provider.OpenableColumns
import android.util.Log
import org.tukaani.xz.XZInputStream
import java.io.BufferedInputStream
import java.io.File
import java.io.FileInputStream
import java.io.FileNotFoundException
import java.io.IOException

/**
 * L'image à écrire, vue par EtchDroid comme un .img brut de taille connue, mais décompressée
 * à la volée depuis le .xz téléchargé : rien n'est décompressé sur le téléphone, à part le début
 * de l'image (la partition de démarrage) qu'on garde en clair pour y mettre la dalle R36S et
 * les fichiers fermés avant l'écriture.
 *
 * Flux servi = [Served.head] (les [Served.headLen] premiers octets, modifiés) puis le reste du .xz.
 */
class ImageProvider : ContentProvider() {

    data class Served(val xz: File, val head: File, val headLen: Long, val size: Long, val name: String)

    companion object {
        private const val TAG = "ZyperImageProvider"
        private const val PREFS = "zyper_served"

        fun authority(ctx: Context) = ctx.packageName + ".zyperimage"

        /** Publie [s] et renvoie l'URI à donner à EtchDroid. */
        fun serve(ctx: Context, s: Served): Uri {
            ctx.getSharedPreferences(PREFS, Context.MODE_PRIVATE).edit()
                .putString("xz", s.xz.path).putString("head", s.head.path)
                .putLong("headLen", s.headLen).putLong("size", s.size).putString("name", s.name)
                .apply()
            return Uri.Builder().scheme("content").authority(authority(ctx)).appendPath(s.name).build()
        }

        fun served(ctx: Context): Served? {
            val p = ctx.getSharedPreferences(PREFS, Context.MODE_PRIVATE)
            val xz = File(p.getString("xz", null) ?: return null)
            val head = File(p.getString("head", null) ?: return null)
            val s = Served(xz, head, p.getLong("headLen", -1), p.getLong("size", -1), p.getString("name", null) ?: return null)
            return s.takeIf { it.size > 0 && it.headLen in 1..it.size && xz.isFile && head.isFile && head.length() == it.headLen }
        }

        fun clear(ctx: Context) = ctx.getSharedPreferences(PREFS, Context.MODE_PRIVATE).edit().clear().apply()
    }

    override fun onCreate() = true

    private fun current(): Served = served(context!!) ?: throw FileNotFoundException("No image to serve")

    override fun query(uri: Uri, projection: Array<out String>?, selection: String?, args: Array<out String>?, sort: String?): Cursor {
        val s = current()
        val cols = projection?.filter { it == OpenableColumns.DISPLAY_NAME || it == OpenableColumns.SIZE }?.toTypedArray()
            ?.takeIf { it.isNotEmpty() } ?: arrayOf(OpenableColumns.DISPLAY_NAME, OpenableColumns.SIZE)
        return MatrixCursor(cols, 1).apply {
            addRow(cols.map { if (it == OpenableColumns.SIZE) s.size else s.name })
        }
    }

    override fun getType(uri: Uri) = "application/octet-stream"

    private class Job(val write: ParcelFileDescriptor) {
        @Volatile var stopped = false
        var thread: Thread? = null
    }

    override fun openFile(uri: Uri, mode: String): ParcelFileDescriptor {
        if (mode != "r") throw FileNotFoundException("Read only")
        val s = current()
        val (read, write) = ParcelFileDescriptor.createReliablePipe()
        val job = Job(write)
        // Chaque ouverture a son propre flux, indépendant : l'écran de progression lit aussi le début
        // de l'image (test UF2) pendant que le service écrit. Les lecteurs courts ferment leur côté
        // pendant l'envoi du début en clair, avant toute décompression : ça ne coûte presque rien.
        job.thread = Thread({
            try {
                ParcelFileDescriptor.AutoCloseOutputStream(write).use { out ->
                    val buf = ByteArray(1 shl 20)
                    var sent = 0L
                    // 1) le début, déjà modifié
                    FileInputStream(s.head).use { h ->
                        while (!job.stopped) {
                            val n = h.read(buf)
                            if (n < 0) break
                            out.write(buf, 0, n); sent += n
                        }
                    }
                    // 2) la suite, décompressée pendant la lecture
                    if (!job.stopped) XZInputStream(BufferedInputStream(FileInputStream(s.xz), 1 shl 16)).use { xz ->
                        var toSkip = s.headLen
                        while (toSkip > 0 && !job.stopped) {
                            val k = xz.skip(toSkip)
                            if (k <= 0) throw IOException("The image is shorter than expected")
                            toSkip -= k
                        }
                        while (!job.stopped) {
                            val n = xz.read(buf)
                            if (n < 0) break
                            out.write(buf, 0, n); sent += n
                        }
                    }
                    if (!job.stopped && sent != s.size) throw IOException("Image size mismatch ($sent of ${s.size})")
                }
            } catch (e: IOException) {
                // Le lecteur a fermé son côté (EtchDroid n'a lu que l'en-tête, ou le travail est arrêté)
                if (!job.stopped && e.message?.contains("EPIPE") != true && e.message?.contains("Broken pipe") != true) {
                    Log.w(TAG, "Serving the image failed", e)
                    runCatching { write.closeWithError(e.message ?: "Image read failed") }
                }
            } catch (e: OutOfMemoryError) {
                Log.e(TAG, "Out of memory while unpacking the image", e)
                runCatching { write.closeWithError("Not enough memory to unpack this image on the phone") }
            } catch (e: Throwable) {
                Log.w(TAG, "Serving the image failed", e)
                runCatching { write.closeWithError(e.message ?: e.javaClass.simpleName) }
            } finally {
            }
        }, "Zyper image stream")
        job.thread!!.start()
        return read
    }

    override fun insert(uri: Uri, values: ContentValues?): Uri? = null
    override fun delete(uri: Uri, selection: String?, selectionArgs: Array<out String>?) = 0
    override fun update(uri: Uri, values: ContentValues?, selection: String?, selectionArgs: Array<out String>?) = 0
}
