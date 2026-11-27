package dev.webcamusb

import android.media.MediaCodec
import android.media.MediaCodecInfo.CodecProfileLevel
import android.media.MediaCodecInfo.EncoderCapabilities
import android.media.MediaFormat
import android.os.Bundle
import android.os.Handler
import android.os.HandlerThread
import android.util.Log
import android.view.Surface
import java.util.concurrent.CountDownLatch
import java.util.concurrent.TimeUnit

private const val AVC = MediaFormat.MIMETYPE_VIDEO_AVC

/**
 * Entrega la configuracion del codificador (SPS/PPS) antes del primer fotograma. Segun el
 * equipo llega en el formato de salida o en un bufer marcado como configuracion.
 */
class ConfigEmitter(private val onConfig: (ByteArray) -> Unit) {
    private var last: ByteArray? = null

    fun offer(csd: ByteArray) {
        if (csd.isEmpty() || last?.contentEquals(csd) == true) return
        last = csd
        onConfig(csd)
    }

    /** Si no llego nada, avisa igualmente: los SPS/PPS van dentro de los fotogramas clave. */
    fun beforeFrame() {
        if (last != null) return
        val empty = ByteArray(0)
        last = empty
        onConfig(empty)
    }
}

/** Codificador H.264 de baja latencia que recibe la camara por [inputSurface]. */
class VideoEncoder(
    mode: Mode,
    bitrate: Int,
    onConfig: (ByteArray) -> Unit,
    private val onFrame: (VideoFrame) -> Unit,
    private val onError: (String) -> Unit = {},
) {
    private val thread = HandlerThread("encoder").apply { start() }
    private val handler = Handler(thread.looper)
    private val codec: MediaCodec = MediaCodec.createEncoderByType(AVC)
    private val config = ConfigEmitter(onConfig)

    @Volatile
    private var stopped = false

    private val callback = object : MediaCodec.Callback() {
        override fun onInputBufferAvailable(codec: MediaCodec, index: Int) {}

        override fun onOutputFormatChanged(codec: MediaCodec, format: MediaFormat) {
            if (stopped) return
            val parts = listOf("csd-0", "csd-1").mapNotNull { key ->
                format.getByteBuffer(key)?.let { buffer ->
                    ByteArray(buffer.remaining()).also { buffer.duplicate().get(it) }
                }
            }
            config.offer(parts.fold(ByteArray(0)) { all, part -> all + part })
        }

        override fun onOutputBufferAvailable(
            codec: MediaCodec,
            index: Int,
            info: MediaCodec.BufferInfo,
        ) {
            if (stopped) return
            try {
                val buffer = codec.getOutputBuffer(index)
                val isConfig = info.flags and MediaCodec.BUFFER_FLAG_CODEC_CONFIG != 0
                if (buffer != null && info.size > 0) {
                    buffer.position(info.offset).limit(info.offset + info.size)
                    val data = ByteArray(info.size).also { buffer.get(it) }
                    if (isConfig) {
                        config.offer(data)
                    } else {
                        config.beforeFrame()
                        val key = info.flags and MediaCodec.BUFFER_FLAG_KEY_FRAME != 0
                        onFrame(VideoFrame(info.presentationTimeUs, key, data))
                    }
                }
                codec.releaseOutputBuffer(index, false)
            } catch (e: IllegalStateException) {
                Log.w(LOG_TAG, "Codificador detenido: ${e.message}")
            }
        }

        override fun onError(codec: MediaCodec, e: MediaCodec.CodecException) {
            if (!stopped) this@VideoEncoder.onError("Error del codificador: ${e.diagnosticInfo}")
        }
    }

    val inputSurface: Surface = try {
        configure(mode, bitrate)
        codec.createInputSurface().also { codec.start() }
    } catch (e: Exception) {
        codec.release()
        thread.quitSafely()
        throw e
    }

    private fun configure(mode: Mode, bitrate: Int) {
        val capabilities = codec.codecInfo.getCapabilitiesForType(AVC)
        val format = avcSurfaceFormat(mode, bitrate).apply {
            if (capabilities.encoderCapabilities
                    .isBitrateModeSupported(EncoderCapabilities.BITRATE_MODE_CBR)
            ) {
                setInteger(MediaFormat.KEY_BITRATE_MODE, EncoderCapabilities.BITRATE_MODE_CBR)
            }
            setInteger(MediaFormat.KEY_MAX_B_FRAMES, 0)
            setInteger(MediaFormat.KEY_LATENCY, 1)
            setInteger(MediaFormat.KEY_PRIORITY, 0)
            setInteger(MediaFormat.KEY_PREPEND_HEADER_TO_SYNC_FRAMES, 1)
        }
        val high = capabilities.profileLevels
            .filter { it.profile == CodecProfileLevel.AVCProfileHigh }
            .maxByOrNull { it.level }
        if (high != null) {
            val withProfile = MediaFormat(format).apply {
                setInteger(MediaFormat.KEY_PROFILE, high.profile)
                setInteger(MediaFormat.KEY_LEVEL, high.level)
            }
            try {
                configureWith(withProfile)
                return
            } catch (e: Exception) {
                Log.w(LOG_TAG, "Sin perfil High: ${e.message}")
                codec.reset()
            }
        }
        configureWith(format)
    }

    private fun configureWith(format: MediaFormat) {
        codec.setCallback(callback, handler)
        codec.configure(format, null, null, MediaCodec.CONFIGURE_FLAG_ENCODE)
    }

    fun requestKeyframe() {
        if (stopped) return
        runCatching {
            codec.setParameters(
                Bundle().apply { putInt(MediaCodec.PARAMETER_KEY_REQUEST_SYNC_FRAME, 0) },
            )
        }
    }

    /** Al volver no quedan llamadas pendientes a onConfig ni onFrame. */
    fun stop() {
        if (stopped) return
        stopped = true
        val done = CountDownLatch(1)
        handler.post {
            runCatching { codec.stop() }
            codec.release()
            inputSurface.release()
            done.countDown()
        }
        done.await(2, TimeUnit.SECONDS)
        thread.quitSafely()
    }
}
