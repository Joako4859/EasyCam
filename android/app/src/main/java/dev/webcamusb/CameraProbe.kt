// Mide que combinaciones de camara, resolucion y fps funcionan de verdad en este equipo.
package dev.webcamusb

import android.annotation.SuppressLint
import android.content.Context
import android.hardware.camera2.CameraCaptureSession
import android.hardware.camera2.CameraCharacteristics
import android.hardware.camera2.CameraDevice
import android.hardware.camera2.CameraManager
import android.hardware.camera2.CameraMetadata
import android.hardware.camera2.CaptureRequest
import android.hardware.camera2.params.OutputConfiguration
import android.hardware.camera2.params.SessionConfiguration
import android.media.MediaCodec
import android.media.MediaCodecInfo
import android.media.MediaCodecList
import android.media.MediaFormat
import android.os.Handler
import android.os.HandlerThread
import android.os.SystemClock
import android.util.Range
import android.util.Size
import android.view.Surface
import java.util.concurrent.CountDownLatch
import java.util.concurrent.Executor
import java.util.concurrent.TimeUnit
import java.util.concurrent.atomic.AtomicReference

val CANDIDATE_SIZES = listOf(640 to 480, 1280 to 720, 1920 to 1080, 2560 to 1440, 3840 to 2160)
val CANDIDATE_FPS = listOf(30, 60)

/**
 * Modos que el equipo declara posibles. minFrameNs es la duracion minima de un fotograma
 * segun la camara y fpsUpper los limites superiores de sus rangos de fps.
 */
fun filterCandidates(
    sizes: Set<Pair<Int, Int>>,
    minFrameNs: (Int, Int) -> Long,
    fpsUpper: Set<Int>,
    encoderOk: (Mode) -> Boolean,
): List<Mode> = CANDIDATE_SIZES.filter { it in sizes }.flatMap { (width, height) ->
    CANDIDATE_FPS.filter { fps ->
        // Un 1 % de margen para las camaras que redondean la duracion.
        fps in fpsUpper && minFrameNs(width, height) <= 1_000_000_000L / fps * 101 / 100
    }.map { Mode(width, height, it) }.filter(encoderOk)
}

/** Un modo sirve si en 2 s entrega al menos el 90 % de los fotogramas. */
fun passes(fps: Int, framesIn2s: Int): Boolean = framesIn2s * 10 >= fps * 18

/** El rango que llega a fps con el minimo mas alto, o null si ninguno llega justo. */
fun pickFpsRange(ranges: List<Pair<Int, Int>>, fps: Int): Pair<Int, Int>? =
    ranges.filter { it.second == fps }.maxByOrNull { it.first }

/** Formato H.264 de entrada por superficie que usan la medicion y la transmision. */
fun avcSurfaceFormat(mode: Mode, bitrate: Int): MediaFormat =
    MediaFormat.createVideoFormat(MediaFormat.MIMETYPE_VIDEO_AVC, mode.width, mode.height).apply {
        setInteger(
            MediaFormat.KEY_COLOR_FORMAT,
            MediaCodecInfo.CodecCapabilities.COLOR_FormatSurface,
        )
        setInteger(MediaFormat.KEY_BIT_RATE, bitrate)
        setInteger(MediaFormat.KEY_FRAME_RATE, mode.fps)
        setInteger(MediaFormat.KEY_I_FRAME_INTERVAL, 1)
    }

fun cameraInfo(id: String, c: CameraCharacteristics, modes: List<Mode>): CameraInfo {
    val facing = when (c.get(CameraCharacteristics.LENS_FACING)) {
        CameraMetadata.LENS_FACING_FRONT -> 0
        CameraMetadata.LENS_FACING_BACK -> 1
        else -> 2
    }
    val zoom = c.get(CameraCharacteristics.CONTROL_ZOOM_RATIO_RANGE) ?: Range(1f, 1f)
    val ev = c.get(CameraCharacteristics.CONTROL_AE_COMPENSATION_RANGE) ?: Range(0, 0)
    val step = c.get(CameraCharacteristics.CONTROL_AE_COMPENSATION_STEP)?.toFloat() ?: 0f
    val autoFocus = c.get(CameraCharacteristics.CONTROL_AF_AVAILABLE_MODES)
        ?.contains(CameraMetadata.CONTROL_AF_MODE_AUTO) == true
    val movableLens =
        (c.get(CameraCharacteristics.LENS_INFO_MINIMUM_FOCUS_DISTANCE) ?: 0f) > 0f
    return CameraInfo(
        id = id,
        facing = facing,
        zoomMin = zoom.lower,
        zoomMax = zoom.upper,
        evMin = ev.lower,
        evMax = ev.upper,
        evStep = step,
        torch = c.get(CameraCharacteristics.FLASH_INFO_AVAILABLE) == true,
        focusLock = autoFocus && movableLens,
        modes = modes,
    )
}

fun fpsRanges(c: CameraCharacteristics): List<Pair<Int, Int>> =
    c.get(CameraCharacteristics.CONTROL_AE_AVAILABLE_TARGET_FPS_RANGES)
        ?.map { it.lower to it.upper }.orEmpty()

class CameraProbe(private val context: Context) {

    private val manager = context.getSystemService(CameraManager::class.java)

    /** Bloqueante: llamar fuera del hilo principal y con el permiso de camara concedido. */
    fun run(onProgress: (String) -> Unit): Caps {
        val thread = HandlerThread("probe").apply { start() }
        val handler = Handler(thread.looper)
        try {
            val cameras = manager.cameraIdList.mapNotNull { id ->
                try {
                    probeCamera(id, handler, onProgress)
                } catch (e: Exception) {
                    onProgress("Cámara $id: no se pudo medir (${e.message})")
                    null
                }
            }
            return Caps(cameras)
        } finally {
            thread.quitSafely()
        }
    }

    private fun probeCamera(id: String, handler: Handler, onProgress: (String) -> Unit): CameraInfo? {
        val characteristics = manager.getCameraCharacteristics(id)
        val map = characteristics.get(CameraCharacteristics.SCALER_STREAM_CONFIGURATION_MAP)
            ?: return null
        val sizes = map.getOutputSizes(MediaCodec::class.java).orEmpty()
            .map { it.width to it.height }.toSet()
        val ranges = fpsRanges(characteristics)
        val candidates = filterCandidates(
            sizes,
            { w, h -> map.getOutputMinFrameDuration(MediaCodec::class.java, Size(w, h)) },
            ranges.map { it.second }.toSet(),
            ::encoderSupports,
        )
        val name = facingName(cameraInfo(id, characteristics, emptyList()).facing)
        val working = candidates.filter { mode ->
            val label = "$name ($id): ${mode.width}x${mode.height} a ${mode.fps} fps"
            onProgress("Probando $label…")
            val frames = try {
                countFrames(id, mode, pickFpsRange(ranges, mode.fps)!!, handler)
            } catch (e: Exception) {
                onProgress("$label: error (${e.message})")
                0
            }
            passes(mode.fps, frames).also {
                onProgress("$label: $frames fotogramas en 2 s, ${if (it) "SIRVE" else "no sirve"}")
            }
        }
        return if (working.isEmpty()) null else cameraInfo(id, characteristics, working)
    }

    private fun encoderSupports(mode: Mode): Boolean {
        val codecs = MediaCodecList(MediaCodecList.REGULAR_CODECS).codecInfos
        return codecs.filter { it.isEncoder }.any { codec ->
            codec.supportedTypes.any { it.equals(MediaFormat.MIMETYPE_VIDEO_AVC, true) } &&
                codec.getCapabilitiesForType(MediaFormat.MIMETYPE_VIDEO_AVC).videoCapabilities
                    .areSizeAndRateSupported(mode.width, mode.height, mode.fps.toDouble())
        }
    }

    /** Fotogramas que salen del codificador durante 2 s, contados desde el primero. */
    @SuppressLint("MissingPermission")
    private fun countFrames(id: String, mode: Mode, range: Pair<Int, Int>, handler: Handler): Int {
        val codec = MediaCodec.createEncoderByType(MediaFormat.MIMETYPE_VIDEO_AVC)
        var surface: Surface? = null
        var device: CameraDevice? = null
        try {
            val bitrate = (mode.width.toLong() * mode.height * mode.fps / 8).toInt()
                .coerceIn(4_000_000, 40_000_000)
            codec.configure(
                avcSurfaceFormat(mode, bitrate), null, null, MediaCodec.CONFIGURE_FLAG_ENCODE,
            )
            val input = codec.createInputSurface()
            surface = input
            codec.start()
            val camera = open(id, handler)
            device = camera
            val session = createSession(camera, input, handler)
            val request = camera.createCaptureRequest(CameraDevice.TEMPLATE_RECORD).apply {
                addTarget(input)
                set(
                    CaptureRequest.CONTROL_AE_TARGET_FPS_RANGE,
                    Range(range.first, range.second),
                )
            }
            session.setRepeatingRequest(request.build(), null, handler)
            return drain(codec)
        } finally {
            device?.close()
            try {
                codec.stop()
            } catch (_: IllegalStateException) {
            }
            codec.release()
            surface?.release()
        }
    }

    private fun drain(codec: MediaCodec): Int {
        val info = MediaCodec.BufferInfo()
        var frames = 0
        var end = SystemClock.elapsedRealtime() + 4000  // espera del primer fotograma
        while (SystemClock.elapsedRealtime() < end) {
            val index = codec.dequeueOutputBuffer(info, 20_000)
            if (index < 0) continue
            val isFrame = info.size > 0 &&
                info.flags and MediaCodec.BUFFER_FLAG_CODEC_CONFIG == 0
            codec.releaseOutputBuffer(index, false)
            if (!isFrame) continue
            if (frames == 0) end = SystemClock.elapsedRealtime() + 2000
            frames++
        }
        return frames
    }

    @SuppressLint("MissingPermission")
    private fun open(id: String, handler: Handler): CameraDevice {
        val done = CountDownLatch(1)
        val result = AtomicReference<CameraDevice?>()
        val abandoned = java.util.concurrent.atomic.AtomicBoolean()
        manager.openCamera(
            id,
            object : CameraDevice.StateCallback() {
                override fun onOpened(camera: CameraDevice) {
                    if (abandoned.get()) camera.close() else result.set(camera)
                    done.countDown()
                }

                override fun onDisconnected(camera: CameraDevice) {
                    camera.close()
                    done.countDown()
                }

                override fun onError(camera: CameraDevice, error: Int) {
                    camera.close()
                    done.countDown()
                }
            },
            handler,
        )
        if (!done.await(4, TimeUnit.SECONDS)) abandoned.set(true)
        return result.get() ?: throw IllegalStateException("no se pudo abrir la cámara")
    }

    private fun createSession(
        camera: CameraDevice,
        surface: Surface,
        handler: Handler,
    ): CameraCaptureSession {
        val done = CountDownLatch(1)
        val result = AtomicReference<CameraCaptureSession?>()
        camera.createCaptureSession(
            SessionConfiguration(
                SessionConfiguration.SESSION_REGULAR,
                listOf(OutputConfiguration(surface)),
                Executor { handler.post(it) },
                object : CameraCaptureSession.StateCallback() {
                    override fun onConfigured(session: CameraCaptureSession) {
                        result.set(session)
                        done.countDown()
                    }

                    override fun onConfigureFailed(session: CameraCaptureSession) {
                        done.countDown()
                    }
                },
            ),
        )
        done.await(4, TimeUnit.SECONDS)
        return result.get() ?: throw IllegalStateException("la cámara rechazó el modo")
    }
}

fun facingName(facing: Int): String = when (facing) {
    0 -> "Frontal"
    1 -> "Trasera"
    else -> "Externa"
}
