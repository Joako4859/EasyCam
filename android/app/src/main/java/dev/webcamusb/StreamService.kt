package dev.webcamusb

import android.app.Notification
import android.app.NotificationChannel
import android.app.NotificationManager
import android.app.PendingIntent
import android.app.Service
import android.content.Intent
import android.content.pm.ServiceInfo
import android.os.IBinder
import android.os.PowerManager
import android.util.Log

/** Servicio en primer plano: transmite aunque la pantalla este apagada. */
class StreamService : Service() {

    companion object {
        @Volatile
        var running = false
            private set

        @Volatile
        var state = "Detenido"
            private set

        /** La pantalla se suscribe para refrescarse; puede llamarse desde cualquier hilo. */
        @Volatile
        var listener: (() -> Unit)? = null
    }

    private var server: LinkServer? = null
    private var source: CameraVideoSource? = null
    private var wakeLock: PowerManager.WakeLock? = null

    override fun onBind(intent: Intent?): IBinder? = null

    override fun onStartCommand(intent: Intent?, flags: Int, startId: Int): Int {
        if (server != null) return START_NOT_STICKY
        try {
            startForeground(1, notification(), ServiceInfo.FOREGROUND_SERVICE_TYPE_CAMERA)
            wakeLock = getSystemService(PowerManager::class.java)
                .newWakeLock(PowerManager.PARTIAL_WAKE_LOCK, "webcamusb:stream")
                .apply { acquire() }
            val video = CameraVideoSource(applicationContext)
            source = video
            running = true
            server = LinkServer(CapsStore(filesDir), video, ::update).also { it.start() }
        } catch (e: Exception) {
            Log.e(LOG_TAG, "No se pudo iniciar", e)
            update("No se pudo iniciar: ${e.message}")
            stopSelf()
        }
        return START_NOT_STICKY
    }

    private fun notification(): Notification {
        val channel =
            NotificationChannel("stream", "Transmisión", NotificationManager.IMPORTANCE_LOW)
        getSystemService(NotificationManager::class.java).createNotificationChannel(channel)
        val open = PendingIntent.getActivity(
            this, 0, Intent(this, MainActivity::class.java), PendingIntent.FLAG_IMMUTABLE,
        )
        return Notification.Builder(this, "stream")
            .setSmallIcon(android.R.drawable.presence_video_online)
            .setContentTitle("Webcam USB activa")
            .setContentIntent(open)
            .setOngoing(true)
            .build()
    }

    private fun update(text: String) {
        state = text
        Log.i(LOG_TAG, text)
        listener?.invoke()
    }

    override fun onDestroy() {
        val failed = server == null
        server?.stop()
        server = null
        source?.stop()
        source = null
        wakeLock?.let { if (it.isHeld) it.release() }
        wakeLock = null
        running = false
        // Si no llego a arrancar, el mensaje de error se queda en pantalla.
        if (failed) listener?.invoke() else update("Detenido")
        super.onDestroy()
    }
}
