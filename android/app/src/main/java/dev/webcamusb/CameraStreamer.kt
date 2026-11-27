package dev.webcamusb

import android.content.Context
import android.hardware.camera2.CameraCaptureSession
import android.hardware.camera2.CameraCharacteristics
import android.hardware.camera2.CameraDevice
import android.hardware.camera2.CameraManager
import android.hardware.camera2.CameraMetadata
import android.hardware.camera2.CaptureRequest
import android.os.Handler
import android.os.HandlerThread
import android.util.Log
import android.util.Range
import android.view.Surface

/** Envia la camara a una superficie y aplica los controles. */
class CameraStreamer(context: Context, private val onError: (String) -> Unit = {}) {

    private class Running(
        val thread: HandlerThread,
        val handler: Handler,
        val characteristics: CameraCharacteristics,
        val device: CameraDevice,
        val session: CameraCaptureSession,
        val target: Surface,
        val range: Pair<Int, Int>?,
    )

    private val manager = context.getSystemService(CameraManager::class.java)
    private var running: Running? = null
    private var focusLocked = false

    @Synchronized
    fun start(cameraId: String, mode: Mode, target: Surface) {
        stop()
        val thread = HandlerThread("camera").apply { start() }
        var device: CameraDevice? = null
        try {
            val handler = Handler(thread.looper)
            val characteristics = manager.getCameraCharacteristics(cameraId)
            val opened = openCamera(manager, cameraId, handler, onError)
            device = opened
            val session = createSession(opened, target, handler)
            val range = pickFpsRange(fpsRanges(characteristics), mode.fps)
            val started =
                Running(thread, handler, characteristics, opened, session, target, range)
            running = started
            focusLocked = false
            val request = builder(started, Controls(1f, 0, false, false))
            session.setRepeatingRequest(request.build(), null, handler)
        } catch (e: Exception) {
            running = null
            device?.close()
            thread.quitSafely()
            throw e
        }
    }

    @Synchronized
    fun apply(c: Controls) {
        val current = running ?: return
        try {
            val request = builder(current, c)
            if (c.focusLocked && !focusLocked) {
                // Un enfoque unico y despues la lente se queda quieta.
                request.set(
                    CaptureRequest.CONTROL_AF_TRIGGER,
                    CameraMetadata.CONTROL_AF_TRIGGER_START,
                )
                current.session.capture(request.build(), null, current.handler)
                request.set(
                    CaptureRequest.CONTROL_AF_TRIGGER,
                    CameraMetadata.CONTROL_AF_TRIGGER_IDLE,
                )
            }
            focusLocked = c.focusLocked
            current.session.setRepeatingRequest(request.build(), null, current.handler)
        } catch (e: Exception) {
            Log.w(LOG_TAG, "No se aplicaron los controles: ${e.message}")
        }
    }

    private fun builder(current: Running, c: Controls): CaptureRequest.Builder {
        val request = current.device.createCaptureRequest(CameraDevice.TEMPLATE_RECORD)
        request.addTarget(current.target)
        current.range?.let {
            request.set(CaptureRequest.CONTROL_AE_TARGET_FPS_RANGE, Range(it.first, it.second))
        }
        if (current.characteristics
                .get(CameraCharacteristics.CONTROL_ZOOM_RATIO_RANGE) != null
        ) {
            request.set(CaptureRequest.CONTROL_ZOOM_RATIO, c.zoom)
        }
        request.set(CaptureRequest.CONTROL_AE_EXPOSURE_COMPENSATION, c.ev)

        val modes = current.characteristics
            .get(CameraCharacteristics.CONTROL_AF_AVAILABLE_MODES) ?: IntArray(0)
        val focus = when {
            c.focusLocked -> CameraMetadata.CONTROL_AF_MODE_AUTO
            CameraMetadata.CONTROL_AF_MODE_CONTINUOUS_VIDEO in modes ->
                CameraMetadata.CONTROL_AF_MODE_CONTINUOUS_VIDEO
            else -> null
        }
        focus?.let { request.set(CaptureRequest.CONTROL_AF_MODE, it) }
        request.set(
            CaptureRequest.FLASH_MODE,
            if (c.torch) CameraMetadata.FLASH_MODE_TORCH else CameraMetadata.FLASH_MODE_OFF,
        )
        return request
    }

    @Synchronized
    fun stop() {
        val current = running ?: return
        running = null
        runCatching { current.session.close() }
        runCatching { current.device.close() }
        current.thread.quitSafely()
    }
}
