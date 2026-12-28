package com.grardb.thorcuts.platform.pad

import android.net.LocalSocket
import android.net.LocalSocketAddress
import java.io.IOException

/**
 * Whether Thor PnP's daemon runs. While it does, the Thor's pad and the controller numbers are
 * its business: our helper runs in front of it (native/src/thorpnp.h), and what
 * [ControllerNumbers.assess] sees is its virtual players, possibly half set up. Assessing them
 * as ours could cycle AYN's setting in the middle of its start.
 */
object ThorPnp {

    /** The daemon's socket for its own app. It hangs up on us at once, but connecting is
     *  enough; it takes the name before it touches anything and holds it until it exits. */
    private const val SOCKET = "thorpnp"

    fun isRunning(): Boolean = try {
        LocalSocket().use {
            it.connect(LocalSocketAddress(SOCKET))
            // Any app can take an abstract name; only root's counts.
            it.peerCredentials.uid == 0
        }
    } catch (_: IOException) {
        false
    }
}
