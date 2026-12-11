package io.github.jason3x.zyperflasher

import android.content.Context
import eu.depau.etchdroid.R
import eu.depau.etchdroid.utils.exception.base.FatalException
import kotlinx.parcelize.Parcelize

/**
 * « Update card » : paramètres transmis au WorkerService d'EtchDroid (même processus).
 * La clé est le nom du fichier image : seule l'image préparée en mode mise à jour déclenche ce mode.
 */
data class UpdateJob(val fileName: String, val skip: Long, val bootLabel: String)

object UpdateRegistry {
    @Volatile
    private var job: UpdateJob? = null

    fun arm(job: UpdateJob) {
        this.job = job
    }

    fun clear() {
        job = null
    }

    fun forFile(fileName: String?): UpdateJob? = job?.takeIf { it.fileName == fileName }
}

/** La carte ne correspond pas à l'image (partitions, console) : rien n'a été écrit. */
@Parcelize
class UpdateRefusedException(override val message: String) : FatalException(message) {
    override fun getUiMessage(context: Context): String =
        context.getString(R.string.zy_err_update_refused, message)
}
