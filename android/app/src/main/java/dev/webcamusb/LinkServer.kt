package dev.webcamusb

import android.net.LocalServerSocket
import android.net.LocalSocket
import android.net.LocalSocketAddress
import android.util.Log
import kotlin.concurrent.thread

const val SOCKET_NAME = "webcamusb"

/** Solo adb (shell, o root si adb corre como root); nunca otra app del telefono. */
fun isAllowedPeer(uid: Int): Boolean = uid == 0 || uid == 2000

/** Atiende a una PC cada vez en un socket local que adb reenvia por el cable. */
class LinkServer(
    private val store: CapsStore,
    private val source: VideoSource,
    private val onState: (String) -> Unit,
) {
    @Volatile
    private var running = false

    @Volatile
    private var client: LocalSocket? = null
    private var server: LocalServerSocket? = null
    private var acceptor: Thread? = null

    /** Lanza IOException si el socket ya esta ocupado. */
    fun start() {
        val listening = LocalServerSocket(SOCKET_NAME)
        server = listening
        running = true
        onState("Esperando a la PC")
        acceptor = thread(name = "link-server") { acceptLoop(listening) }
    }

    private fun acceptLoop(listening: LocalServerSocket) {
        while (running) {
            val socket = try {
                listening.accept()
            } catch (e: Exception) {
                Log.w(LOG_TAG, "accept: ${e.message}")
                break
            }
            try {
                if (!running) continue
                if (!isAllowedPeer(socket.peerCredentials.uid)) {
                    Log.w(LOG_TAG, "Conexion rechazada: uid ${socket.peerCredentials.uid}")
                    continue
                }
                client = socket
                onState("PC conectada")
                LinkSession(
                    socket.inputStream, socket.outputStream, store.load(), source, onState,
                ) { shutdown(socket) }.run()
                if (running) onState("Esperando a la PC")
            } catch (e: Exception) {
                Log.e(LOG_TAG, "Conexion fallida", e)
                source.stop()
            } finally {
                client = null
                shutdown(socket)
            }
        }
    }

    private fun shutdown(socket: LocalSocket) {
        // close() solo no despierta una lectura bloqueada.
        runCatching { socket.shutdownInput() }
        runCatching { socket.shutdownOutput() }
        runCatching { socket.close() }
    }

    fun stop() {
        if (!running) return
        running = false
        client?.let(::shutdown)
        // close() tampoco despierta a accept(): se hace con una conexion propia.
        runCatching {
            LocalSocket().use { it.connect(LocalSocketAddress(SOCKET_NAME)) }
        }
        acceptor?.join(2000)
        runCatching { server?.close() }
        server = null
    }
}
