// Conversacion con la PC sobre un par de flujos. No depende de Android.
package dev.webcamusb

import java.io.BufferedOutputStream
import java.io.IOException
import java.io.InputStream
import java.io.OutputStream
import java.util.concurrent.locks.ReentrantLock
import kotlin.concurrent.thread
import kotlin.concurrent.withLock

/** Camara y codificador, vistos desde la conexion. */
interface VideoSource {
    /** Lanza una excepcion si la camara o el codificador no arrancan. */
    fun start(request: StartRequest, listener: VideoListener)
    fun apply(controls: Controls)
    fun requestKeyframe()
    fun stop()
}

interface VideoListener {
    fun onConfig(c: VideoConfig)
    fun onFrame(f: VideoFrame)
    fun onError(status: Status)
}

/** Ajusta los controles pedidos a lo que la camara admite. */
fun clampControls(c: Controls, info: CameraInfo): Controls = Controls(
    zoom = if (c.zoom.isNaN()) info.zoomMin else c.zoom.coerceIn(info.zoomMin, info.zoomMax),
    ev = c.ev.coerceIn(info.evMin, info.evMax),
    focusLocked = c.focusLocked && info.focusLock,
    torch = c.torch && info.torch,
)

class LinkSession(
    private val input: InputStream,
    private val output: OutputStream,
    private val caps: Caps?,
    private val source: VideoSource,
    private val onState: (String) -> Unit = {},
    private val close: () -> Unit,
) : VideoListener {

    private val lock = ReentrantLock()
    private val ready = lock.newCondition()
    private val control = ArrayDeque<Message>() // nunca se descarta
    private val frames = OutgoingQueue()
    private var closing = false

    private var camera: CameraInfo? = null // la que esta transmitiendo
    private var controls = Controls(1f, 0, focusLocked = false, torch = false)

    /** Bloquea hasta que la conexion termina. */
    fun run() {
        val writer = thread(name = "link-writer") { writeLoop() }
        try {
            send(Hello(role = 1).toMessage())
            if (caps == null || caps.cameras.isEmpty()) {
                send(Status(3, "Toca «Medir cámara» en el teléfono").toMessage())
            } else {
                send(caps.toMessage())
            }
            val hello = readMessage(input)?.let(Hello::parse) ?: return
            if (hello.version != PROTOCOL_VERSION) {
                onState("La PC usa otra versión del protocolo")
                return
            }
            readLoop()
        } catch (_: IOException) {
            // Se corto la conexion.
        } finally {
            source.stop()
            lock.withLock {
                closing = true
                ready.signalAll()
            }
            writer.join(1000)
            close()
            writer.join(1000)
        }
    }

    private fun readLoop() {
        while (true) {
            val message = readMessage(input) ?: return
            when (message.type) {
                MsgType.START -> StartRequest.parse(message)?.let(::startVideo)
                MsgType.STOP -> stopVideo()
                MsgType.CONTROLS -> Controls.parse(message)?.let { requested ->
                    controls = requested
                    camera?.let { source.apply(clampControls(requested, it)) }
                }
                MsgType.KEYFRAME -> if (camera != null) source.requestKeyframe()
                else -> {}
            }
        }
    }

    private fun startVideo(request: StartRequest) {
        val chosen = caps?.cameras?.firstOrNull { it.id == request.cameraId }
        val mode = Mode(request.width, request.height, request.fps)
        if (chosen == null || mode !in chosen.modes) {
            onError(Status(1, "Modo no disponible: ${mode.width}x${mode.height} a ${mode.fps}"))
            return
        }
        stopVideo()
        frames.clear()
        try {
            val bitrate = request.bitrate.coerceIn(1_000_000, 80_000_000)
            source.start(request.copy(bitrate = bitrate), this)
            camera = chosen
            source.apply(clampControls(controls, chosen))
            onState("Transmitiendo ${mode.width}x${mode.height} a ${mode.fps} fps")
        } catch (e: Exception) {
            stopVideo()
            onError(Status(1, "No se pudo iniciar la cámara: ${e.message}"))
        }
    }

    private fun stopVideo() {
        source.stop()
        if (camera != null) onState("PC conectada")
        camera = null
    }

    private fun send(message: Message) = lock.withLock {
        control.addLast(message)
        ready.signalAll()
    }

    override fun onConfig(c: VideoConfig) = lock.withLock {
        frames.clear() // lo pendiente pertenece a la configuracion anterior
        control.addLast(c.toMessage())
        ready.signalAll()
    }

    override fun onFrame(f: VideoFrame) {
        val needsKey = lock.withLock {
            frames.push(f).also { ready.signalAll() }
        }
        if (needsKey) source.requestKeyframe()
    }

    override fun onError(status: Status) {
        onState(status.text)
        send(status.toMessage())
    }

    private fun writeLoop() {
        val out = BufferedOutputStream(output, 1 shl 16)
        try {
            while (true) {
                val message = lock.withLock {
                    var next = control.removeFirstOrNull() ?: frames.poll()?.toMessage()
                    while (next == null && !closing) {
                        ready.await()
                        next = control.removeFirstOrNull() ?: frames.poll()?.toMessage()
                    }
                    next
                } ?: return
                writeMessage(out, message)
                out.flush()
            }
        } catch (_: IOException) {
            close()
        }
    }
}
