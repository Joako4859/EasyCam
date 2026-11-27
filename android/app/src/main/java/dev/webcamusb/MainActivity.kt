package dev.webcamusb

import android.Manifest
import android.app.Activity
import android.content.pm.PackageManager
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

class MainActivity : Activity() {

    private lateinit var measureButton: Button
    private lateinit var output: TextView
    private val store by lazy { CapsStore(filesDir) }

    override fun onCreate(savedInstanceState: Bundle?) {
        super.onCreate(savedInstanceState)
        measureButton = Button(this).apply {
            text = "Medir cámara"
            setOnClickListener { measureWithPermission() }
        }
        output = TextView(this).apply { textSize = 15f }
        val column = LinearLayout(this).apply {
            orientation = LinearLayout.VERTICAL
            setPadding(32, 32, 32, 32)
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

    private fun measureWithPermission() {
        if (checkSelfPermission(Manifest.permission.CAMERA) == PackageManager.PERMISSION_GRANTED) {
            measure()
        } else {
            requestPermissions(arrayOf(Manifest.permission.CAMERA), 1)
        }
    }

    override fun onRequestPermissionsResult(
        requestCode: Int,
        permissions: Array<out String>,
        grantResults: IntArray,
    ) {
        if (grantResults.firstOrNull() == PackageManager.PERMISSION_GRANTED) measure()
        else output.text = "Sin permiso de cámara no se puede medir."
    }

    private fun measure() {
        measureButton.isEnabled = false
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
                measureButton.isEnabled = true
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
