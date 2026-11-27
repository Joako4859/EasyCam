package dev.webcamusb

import android.content.Context

/** La fuente de video real: la camara conectada al codificador. */
class CameraVideoSource(private val context: Context) : VideoSource {

    @Volatile
    private var encoder: VideoEncoder? = null
    private var camera: CameraStreamer? = null

    @Synchronized
    override fun start(request: StartRequest, listener: VideoListener) {
        stop()
        val mode = Mode(request.width, request.height, request.fps)
        val started = VideoEncoder(
            mode,
            request.bitrate,
            onConfig = { csd ->
                listener.onConfig(VideoConfig(mode.width, mode.height, mode.fps, csd))
            },
            onFrame = listener::onFrame,
            onError = { listener.onError(Status(2, it)) },
        )
        encoder = started
        val streamer = CameraStreamer(context) { listener.onError(Status(1, it)) }
        camera = streamer
        streamer.start(request.cameraId, mode, started.inputSurface)
    }

    @Synchronized
    override fun apply(controls: Controls) {
        camera?.apply(controls)
    }

    // Sin candado: llega desde el hilo del codificador mientras stop() lo espera.
    override fun requestKeyframe() {
        encoder?.requestKeyframe()
    }

    @Synchronized
    override fun stop() {
        camera?.stop()
        camera = null
        val old = encoder
        encoder = null
        old?.stop()
    }
}
