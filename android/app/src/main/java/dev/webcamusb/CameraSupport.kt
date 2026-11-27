// Apertura bloqueante de la camara, compartida por la medicion y la transmision.
package dev.webcamusb

import android.annotation.SuppressLint
import android.hardware.camera2.CameraCaptureSession
import android.hardware.camera2.CameraDevice
import android.hardware.camera2.CameraManager
import android.hardware.camera2.params.OutputConfiguration
import android.hardware.camera2.params.SessionConfiguration
import android.os.Handler
import android.view.Surface
import java.util.concurrent.CountDownLatch
import java.util.concurrent.Executor
import java.util.concurrent.TimeUnit
import java.util.concurrent.atomic.AtomicBoolean
import java.util.concurrent.atomic.AtomicReference

/**
 * Abre la camara; no llamar desde el hilo de handler. onLost avisa si se pierde despues.
 */
@SuppressLint("MissingPermission")
fun openCamera(
    manager: CameraManager,
    id: String,
    handler: Handler,
    onLost: (String) -> Unit = {},
): CameraDevice {
    val done = CountDownLatch(1)
    val result = AtomicReference<CameraDevice?>()
    val abandoned = AtomicBoolean()
    manager.openCamera(
        id,
        object : CameraDevice.StateCallback() {
            override fun onOpened(camera: CameraDevice) {
                if (abandoned.get()) camera.close() else result.set(camera)
                done.countDown()
            }

            override fun onDisconnected(camera: CameraDevice) {
                camera.close()
                if (result.get() != null) onLost("Otra aplicación tomó la cámara")
                done.countDown()
            }

            override fun onError(camera: CameraDevice, error: Int) {
                camera.close()
                if (result.get() != null) onLost("Error de la cámara ($error)")
                done.countDown()
            }
        },
        handler,
    )
    if (!done.await(4, TimeUnit.SECONDS)) abandoned.set(true)
    return result.get() ?: throw IllegalStateException("no se pudo abrir la cámara")
}

fun createSession(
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
