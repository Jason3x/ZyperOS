package io.github.jason3x.zyperflasher

import android.content.Context
import android.net.Uri
import android.os.ParcelFileDescriptor
import android.provider.DocumentsContract
import eu.depau.etchdroid.R
import org.json.JSONObject
import java.io.IOException

/**
 * Opération sur la partition FAT32 (via le Storage Access Framework, sans root).
 *  - op = "copy"         : from -> to (chemins relatifs à la racine choisie)
 *  - op = "replace_line" : file, match (regex) -> with (remplace chaque ligne qui correspond)
 */
data class PatchOp(
    val op: String,
    val from: String? = null,
    val to: String? = null,
    val file: String? = null,
    val match: String? = null,
    val with: String? = null,
)

data class PatchProfile(val id: String, val label: String, val ops: List<PatchOp>)

object BootPatcher {
    private const val PROFILES_ASSET = "patch_profiles.json"

    fun loadProfiles(context: Context): List<PatchProfile> = try {
        val text = context.assets.open(PROFILES_ASSET).bufferedReader().use { it.readText() }
        val arr = JSONObject(text).getJSONArray("profiles")
        List(arr.length()) { i ->
            val p = arr.getJSONObject(i)
            val ops = p.getJSONArray("ops")
            PatchProfile(
                id = p.getString("id"),
                label = p.optString("label", p.getString("id")),
                ops = List(ops.length()) { j ->
                    val o = ops.getJSONObject(j)
                    PatchOp(
                        op = o.getString("op"),
                        from = o.optString("from").ifEmpty { null },
                        to = o.optString("to").ifEmpty { null },
                        file = o.optString("file").ifEmpty { null },
                        match = o.optString("match").ifEmpty { null },
                        with = if (o.has("with")) o.getString("with") else null,
                    )
                }
            )
        }
    } catch (e: Exception) {
        emptyList()
    }


    /** Liste les *.dtb de la partition (chemins relatifs), jusqu'à [maxDepth] niveaux de dossiers. */
    fun listDtbs(context: Context, tree: Uri, maxDepth: Int): List<String> {
        val out = mutableListOf<String>()
        fun walk(docId: String, prefix: String, depth: Int) {
            for (n in children(context, tree, docId)) {
                val rel = if (prefix.isEmpty()) n.name else "$prefix/${n.name}"
                if (n.mime == DocumentsContract.Document.MIME_TYPE_DIR) {
                    if (depth < maxDepth) walk(n.docId, rel, depth + 1)
                } else if (n.name.endsWith(".dtb", ignoreCase = true)) {
                    out += rel
                }
            }
        }
        walk(DocumentsContract.getTreeDocumentId(tree), "", 0)
        return out.sorted()
    }

    /** Écrit [data] dans [path] en créant les dossiers manquants (ex. closed/). */
    fun putFile(context: Context, tree: Uri, path: String, data: ByteArray) {
        var parentId = DocumentsContract.getTreeDocumentId(tree)
        for (d in parts(path).dropLast(1)) {
            val existing = children(context, tree, parentId).firstOrNull { it.name.equals(d, ignoreCase = true) }
            parentId = existing?.docId ?: run {
                val created = DocumentsContract.createDocument(
                    context.contentResolver, docUri(tree, parentId), DocumentsContract.Document.MIME_TYPE_DIR, d
                ) ?: throw IOException(context.getString(R.string.zy_err_create, d))
                DocumentsContract.getDocumentId(created)
            }
        }
        writeFile(context, tree, path, data)
    }

    /** Valeur active (ligne non commentée) de CLE=VALEUR dans [file], ou null. */
    fun readKey(context: Context, tree: Uri, file: String, key: String): String? {
        val text = try {
            readFile(context, tree, file).toString(Charsets.UTF_8)
        } catch (e: IOException) {
            return null
        }
        val re = Regex("^\\s*" + Regex.escape(key) + "\\s*=\\s*(.*?)\\s*$")
        return text.lineSequence()
            .map { it.trimEnd('\r') }
            .filter { !it.trimStart().startsWith("#") }
            .mapNotNull { re.find(it)?.groupValues?.get(1) }
            .lastOrNull()
    }

    /**
     * Écrit CLE=VALEUR dans [file] : remplace la ligne active, sinon l'insère sous l'exemple commenté
     * (#CLE=...), sinon l'ajoute à la fin. Sauvegarde unique en <file>.zyper.bak.
     */
    fun setKey(context: Context, tree: Uri, file: String, key: String, value: String): String {
        val exists = resolve(context, tree, file) != null
        val original = if (exists) readFile(context, tree, file).toString(Charsets.UTF_8) else ""
        val nl = if (original.contains("\r\n")) "\r\n" else "\n"
        val lines = if (original.isEmpty()) mutableListOf() else original.split(nl).toMutableList()
        val newLine = "$key=$value"

        val active = Regex("^\\s*" + Regex.escape(key) + "\\s*=")
        var replaced = false
        for (i in lines.indices) {
            if (active.containsMatchIn(lines[i])) {
                lines[i] = newLine
                replaced = true
            }
        }
        if (!replaced) {
            val commented = Regex("^\\s*#\\s*" + Regex.escape(key) + "\\s*=")
            val at = lines.indexOfLast { commented.containsMatchIn(it) }
            when {
                at >= 0 -> lines.add(at + 1, newLine)
                lines.isNotEmpty() && lines.last().isEmpty() -> lines.add(lines.size - 1, newLine)
                else -> lines.add(newLine)
            }
        }
        var patched = lines.joinToString(nl)
        if (!patched.endsWith(nl)) patched += nl

        if (exists && resolve(context, tree, "$file.zyper.bak") == null) {
            writeFile(context, tree, "$file.zyper.bak", original.toByteArray(Charsets.UTF_8))
        }
        writeFile(context, tree, file, patched.toByteArray(Charsets.UTF_8))
        return "✔ $file : $newLine"
    }

    /** Panels disponibles = overlays/panel-<nom>.dtbo présents sur la partition (y compris panel-mine). */
    /** Nom affiché de la racine choisie : c'est le nom (label) de la partition, ex. « R36SBOOT ». */
    fun rootName(context: Context, tree: Uri): String? = try {
        val uri = docUri(tree, DocumentsContract.getTreeDocumentId(tree))
        context.contentResolver.query(
            uri, arrayOf(DocumentsContract.Document.COLUMN_DISPLAY_NAME), null, null, null
        )?.use { c -> if (c.moveToFirst()) c.getString(0) else null }
    } catch (e: Exception) {
        null
    }

    /** Reconnaît la console d'après le nom de la partition de démarrage (PX2BOOT, BRICKBOOT, SMARTBOOT, R36SBOOT). */
    fun detectHandheld(context: Context, tree: Uri): Handheld? {
        val name = rootName(context, tree)?.trim() ?: return null
        return Handheld.entries.firstOrNull {
            it.bootLabel.equals(name, ignoreCase = true) || name.contains(it.bootLabel, ignoreCase = true)
        }
    }

    fun listPanels(context: Context, tree: Uri): List<String> {
        val dir = resolve(context, tree, ZyperConfig.OVERLAYS_DIR) ?: return emptyList()
        val order = ZyperConfig.PANEL_TRY_ORDER
        return children(context, tree, dir.docId)
            .map { it.name }
            .filter { it.startsWith("panel-", ignoreCase = true) && it.endsWith(".dtbo", ignoreCase = true) }
            .map { it.substring(6, it.length - 5) }
            .sortedWith(compareBy({ order.indexOf(it).let { i -> if (i < 0) order.size else i } }, { it }))
    }

    /** Noms de fichiers .dtb présents (slots a/ et b/), sans doublons. */
    fun listDtbNames(context: Context, tree: Uri): List<String> =
        listDtbs(context, tree, 2).map { it.substringAfterLast('/') }.distinct().sorted()

    /** Applique le profil ; retourne les lignes de journal. Lève une exception à la première erreur. */
    fun apply(context: Context, tree: Uri, profile: PatchProfile): List<String> {
        val log = mutableListOf<String>()
        for (op in profile.ops) {
            when (op.op) {
                "copy" -> {
                    val from = op.from ?: throw IOException("Invalid patch profile: copy needs 'from'")
                    val to = op.to ?: throw IOException("Invalid patch profile: copy needs 'to'")
                    val data = readFile(context, tree, from)
                    writeFile(context, tree, to, data)
                    log += context.getString(R.string.zy_log_copy, from, to, data.size)
                }

                "replace_line" -> {
                    val file = op.file ?: throw IOException("Invalid patch profile: replace_line needs 'file'")
                    val re = Regex(op.match ?: throw IOException("Invalid patch profile: replace_line needs 'match'"))
                    val with = op.with ?: throw IOException("Invalid patch profile: replace_line needs 'with'")
                    val original = readFile(context, tree, file).toString(Charsets.UTF_8)
                    var hits = 0
                    val patched = original.split("\n").joinToString("\n") { line ->
                        val cr = line.endsWith("\r")
                        val body = if (cr) line.dropLast(1) else line
                        if (re.containsMatchIn(body)) {
                            hits++
                            if (cr) "$with\r" else with
                        } else line
                    }
                    if (hits == 0) throw IOException(context.getString(R.string.zy_err_no_line, file, op.match))
                    // Sauvegarde unique avant la première modification
                    if (resolve(context, tree, "$file.zyper.bak") == null) {
                        writeFile(context, tree, "$file.zyper.bak", original.toByteArray(Charsets.UTF_8))
                    }
                    writeFile(context, tree, file, patched.toByteArray(Charsets.UTF_8))
                    log += context.getString(R.string.zy_log_lines, file, hits)
                }

                else -> throw IOException("Unknown operation: ${op.op}")
            }
        }
        return log
    }

    // ---- Storage Access Framework -------------------------------------------------------------

    private class Node(val docId: String, val name: String, val mime: String)

    private fun children(ctx: Context, tree: Uri, parentDocId: String): List<Node> {
        val uri = DocumentsContract.buildChildDocumentsUriUsingTree(tree, parentDocId)
        val out = mutableListOf<Node>()
        ctx.contentResolver.query(
            uri,
            arrayOf(
                DocumentsContract.Document.COLUMN_DOCUMENT_ID,
                DocumentsContract.Document.COLUMN_DISPLAY_NAME,
                DocumentsContract.Document.COLUMN_MIME_TYPE,
            ),
            null, null, null
        )?.use { c ->
            while (c.moveToNext()) out += Node(c.getString(0), c.getString(1), c.getString(2))
        }
        return out
    }

    private fun parts(path: String) = path.split('/').filter { it.isNotEmpty() }

    private fun resolve(ctx: Context, tree: Uri, path: String): Node? {
        var docId = DocumentsContract.getTreeDocumentId(tree)
        var node: Node? = null
        for (part in parts(path)) {
            node = children(ctx, tree, docId).firstOrNull { it.name.equals(part, ignoreCase = true) }
                ?: return null
            docId = node.docId
        }
        return node
    }

    private fun docUri(tree: Uri, docId: String) = DocumentsContract.buildDocumentUriUsingTree(tree, docId)

    private fun readFile(ctx: Context, tree: Uri, path: String): ByteArray {
        val node = resolve(ctx, tree, path) ?: throw IOException(ctx.getString(R.string.zy_err_file_not_found, path))
        return ctx.contentResolver.openInputStream(docUri(tree, node.docId))?.use { it.readBytes() }
            ?: throw IOException(ctx.getString(R.string.zy_err_read, path))
    }

    private fun writeFile(ctx: Context, tree: Uri, path: String, data: ByteArray) {
        val p = parts(path)
        if (p.isEmpty()) throw IOException("Empty path")
        val name = p.last()

        // dossier parent (doit exister)
        var parentId = DocumentsContract.getTreeDocumentId(tree)
        for (dir in p.dropLast(1)) {
            parentId = children(ctx, tree, parentId).firstOrNull { it.name.equals(dir, true) }?.docId
                ?: throw IOException(ctx.getString(R.string.zy_err_folder_not_found, dir, path))
        }

        val existing = children(ctx, tree, parentId).firstOrNull { it.name.equals(name, true) }
        val target: Uri = if (existing != null) {
            docUri(tree, existing.docId)
        } else {
            val created = DocumentsContract.createDocument(
                ctx.contentResolver, docUri(tree, parentId), "application/octet-stream", name
            ) ?: throw IOException(ctx.getString(R.string.zy_err_create, path))
            // Certains fournisseurs ajoutent une extension (.bin) : on remet le nom voulu.
            val actual = children(ctx, tree, parentId)
                .firstOrNull { docUri(tree, it.docId) == created }?.name
            if (actual != null && actual != name) {
                DocumentsContract.renameDocument(ctx.contentResolver, created, name) ?: created
            } else created
        }

        val pfd = ctx.contentResolver.openFileDescriptor(target, "wt")
            ?: throw IOException(ctx.getString(R.string.zy_err_write, path))
        ParcelFileDescriptor.AutoCloseOutputStream(pfd).use { out ->
            out.write(data)
            out.flush()
            // Certains fournisseurs SAF refusent fsync : on tente, sans échouer.
            try {
                out.fd.sync()
            } catch (_: Exception) {
            }
        }
    }
}
