package dev.webcamusb

import android.Manifest
import android.app.Activity
import android.content.Intent
import android.content.pm.PackageManager
import android.os.Build
import android.os.Bundle
import android.util.Log
import android.view.ViewGroup.LayoutParams.MATCH_PARENT
import android.view.ViewGroup.LayoutParams.WRAP_CONTENT
import android.view.WindowInsets
import android.view.WindowManager
import android.widget.Button
import android.widget.LinearLayout
import android.widget.ScrollView
import android.widget.TextView
import kotlin.concurrent.thread

const val LOG_TAG = "WebcamUsb"

private const val ASK_TO_MEASURE = 1
private const val ASK_TO_STREAM = 2

class MainActivity : Activity() {

    private lateinit var status: TextView
    private lateinit var streamButton: Button
    private lateinit var measureButton: Button
    private lateinit var output: TextView
    private val store by lazy { CapsStore(filesDir) }
    private var measuring = false

    override fun onCreate(savedInstanceState: Bundle?) {
        super.onCreate(savedInstanceState)
        status = TextView(this).apply { textSize = 20f }
        streamButton = Button(this).apply {
            setOnClickListener {
                if (StreamService.running) {
                    stopService(Intent(this@MainActivity, StreamService::class.java))
                } else {
                    withPermissions(ASK_TO_STREAM)
                }
            }
        }
        measureButton = Button(this).apply {
            text = "Medir cámara"
            setOnClickListener { withPermissions(ASK_TO_MEASURE) }
        }
        output = TextView(this).apply { textSize = 15f }
        val column = LinearLayout(this).apply {
            orientation = LinearLayout.VERTICAL
            setPadding(32, 32, 32, 32)
            addView(status, MATCH_PARENT, WRAP_CONTENT)
            addView(streamButton, MATCH_PARENT, WRAP_CONTENT)
            addView(measureButton, MATCH_PARENT, WRAP_CONTENT)
            addView(output, MATCH_PARENT, WRAP_CONTENT)
        }
        val root = ScrollView(this).apply {
            addView(column)
            // Sin esto, Android 15 o posterior dibuja bajo las barras del sistema.
            setOnApplyWindowInsetsListener { view, insets ->
                val bars = insets.getInsets(WindowInsets.Type.systemBars())
                view.setPadding(bars.left, bars.top, bars.right, bars.bottom)
                WindowInsets.CONSUMED
            }
        }
        setContentView(root)
        output.text = store.load()?.let(::describe)
            ?: "Toca «Medir cámara» una vez. Tarda un par de minutos."
    }

    override fun onStart() {
        super.onStart()
        StreamService.listener = { runOnUiThread(::refresh) }
        refresh()
    }

    override fun onStop() {
        StreamService.listener = null
        super.onStop()
    }

    private fun refresh() {
        status.text = StreamService.state
        streamButton.text = if (StreamService.running) "Detener" else "Iniciar"
        streamButton.isEnabled = !measuring
        // La medicion y la transmision no pueden usar la camara a la vez.
        measureButton.isEnabled = !measuring && !StreamService.running
    }

    private fun withPermissions(request: Int) {
        val wanted = buildList {
            add(Manifest.permission.CAMERA)
            if (request == ASK_TO_STREAM && Build.VERSION.SDK_INT >= 33) {
                add(Manifest.permission.POST_NOTIFICATIONS)
            }
        }.filter { checkSelfPermission(it) != PackageManager.PERMISSION_GRANTED }
        if (wanted.isEmpty()) proceed(request)
        else requestPermissions(wanted.toTypedArray(), request)
    }

    override fun onRequestPermissionsResult(
        requestCode: Int,
        permissions: Array<out String>,
        grantResults: IntArray,
    ) {
        // Solo la camara es imprescindible; sin notificaciones tambien funciona.
        if (checkSelfPermission(Manifest.permission.CAMERA) == PackageManager.PERMISSION_GRANTED) {
            proceed(requestCode)
        } else {
            output.text = "Sin permiso de cámara la aplicación no puede funcionar."
        }
    }

    private fun proceed(request: Int) {
        if (request == ASK_TO_MEASURE) {
            measure()
            return
        }
        if (store.load() == null) {
            output.text = "Primero toca «Medir cámara»."
            return
        }
        startForegroundService(Intent(this, StreamService::class.java))
    }

    private fun measure() {
        measuring = true
        refresh()
        window.addFlags(WindowManager.LayoutParams.FLAG_KEEP_SCREEN_ON)
        output.text = "Midiendo… deja el teléfono quieto, con luz y sin salir de la app.\n"
        thread(name = "medicion") {
            val result = runCatching {
                val caps = CameraProbe(applicationContext).run { line ->
                    Log.i(LOG_TAG, line)
                    runOnUiThread { output.append("$line\n") }
                }
                // Una medicion sin resultados no borra la anterior.
                if (caps.cameras.isNotEmpty()) store.save(caps)
                caps
            }
            runOnUiThread {
                measuring = false
                refresh()
                window.clearFlags(WindowManager.LayoutParams.FLAG_KEEP_SCREEN_ON)
                val summary = result.fold(::describe) { "La medición falló: ${it.message}" }
                summary.lines().forEach { Log.i(LOG_TAG, it) }
                output.text = "$summary\n\n${output.text}"
            }
        }
    }

    private fun describe(caps: Caps): String {
        if (caps.cameras.isEmpty()) return "Ningún modo funcionó."
        return caps.cameras.joinToString("\n\n", prefix = "RESULTADO\n") { camera ->
            val modes = camera.modes.joinToString("\n") {
                "  ${it.width}x${it.height} a ${it.fps} fps"
            }
            "${facingName(camera.facing)} (cámara ${camera.id}), zoom " +
                "${camera.zoomMin}–${camera.zoomMax}:\n$modes"
        }
    }
}
