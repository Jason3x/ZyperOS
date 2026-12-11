package io.github.jason3x.zyperflasher

import android.content.BroadcastReceiver
import android.content.Context
import android.content.Intent
import android.content.IntentFilter
import android.hardware.usb.UsbConstants
import android.hardware.usb.UsbDevice
import android.hardware.usb.UsbEndpoint
import android.hardware.usb.UsbInterface
import android.hardware.usb.UsbManager
import android.util.Log
import androidx.core.content.ContextCompat
import me.jahnen.libaums.core.usb.UsbCommunication
import me.jahnen.libaums.core.usb.UsbCommunicationFactory

/**
 * Garde le lecteur de carte « réservé » par l'appli après l'écriture : tant que l'interface USB est
 * réclamée par l'appli, Android ne remonte pas la carte (pas de nouveau scan, pas de fsck, pas de
 * notification). C'est ce que fait R36S Installer entre la fin du flash et le choix du DTB.
 * Relâché quand on débranche le lecteur, qu'on lance une autre écriture, ou qu'on ouvre la carte
 * depuis Android (section « Carte déjà flashée ? »).
 */
object CardHold {
    private const val TAG = "ZyperCardHold"
    private val held = mutableListOf<UsbCommunication>()
    private var receiver: BroadcastReceiver? = null

    val active: Boolean get() = synchronized(held) { held.isNotEmpty() }

    /** true si au moins un lecteur est maintenant gardé. À appeler hors du thread principal. */
    fun acquire(context: Context): Boolean {
        val app = context.applicationContext
        val mgr = app.getSystemService(Context.USB_SERVICE) as UsbManager
        release()
        for (dev in mgr.deviceList.values) {
            if (!mgr.hasPermission(dev)) continue
            val (itf, eps) = massStorage(dev) ?: continue
            try {
                val comm = UsbCommunicationFactory.createUsbCommunication(mgr, dev, itf, eps.second, eps.first)
                synchronized(held) { held += comm }
            } catch (e: Exception) {
                Log.w(TAG, "Could not hold ${dev.deviceName}", e)
            }
        }
        if (!active) return false
        if (receiver == null) {
            val r = object : BroadcastReceiver() {
                override fun onReceive(c: Context, i: Intent) { release() }
            }
            ContextCompat.registerReceiver(app, r, IntentFilter(UsbManager.ACTION_USB_DEVICE_DETACHED), ContextCompat.RECEIVER_NOT_EXPORTED)
            receiver = r
            lastContext = app
        }
        return true
    }

    private var lastContext: Context? = null

    fun release() {
        synchronized(held) {
            held.forEach { runCatching { it.close() } }
            held.clear()
        }
        val r = receiver
        if (r != null) {
            runCatching { lastContext?.unregisterReceiver(r) }
            receiver = null
        }
    }

    /** (interface, (endpoint IN, endpoint OUT)) d'un lecteur USB de stockage (SCSI, bulk-only). */
    private fun massStorage(dev: UsbDevice): Pair<UsbInterface, Pair<UsbEndpoint, UsbEndpoint>>? {
        for (n in 0 until dev.interfaceCount) {
            val itf = dev.getInterface(n)
            if (itf.interfaceClass != UsbConstants.USB_CLASS_MASS_STORAGE || itf.interfaceSubclass != 6 || itf.interfaceProtocol != 80) continue
            var inEp: UsbEndpoint? = null
            var outEp: UsbEndpoint? = null
            for (e in 0 until itf.endpointCount) {
                val ep = itf.getEndpoint(e)
                if (ep.type == UsbConstants.USB_ENDPOINT_XFER_BULK) {
                    if (ep.direction == UsbConstants.USB_DIR_IN) inEp = ep else outEp = ep
                }
            }
            if (inEp != null && outEp != null) return itf to (inEp to outEp)
        }
        return null
    }
}
