package dev.webcamusb

import android.Manifest
import android.app.Activity
import android.content.Intent
import android.content.pm.PackageManager
import android.content.res.ColorStateList
import android.graphics.Color
import android.graphics.drawable.GradientDrawable
import android.graphics.drawable.RippleDrawable
import android.os.Build
import android.os.Bundle
import android.util.Log
import android.view.Gravity
import android.view.View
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

private val BACKGROUND = Color.parseColor("#0F1115")
private val TEXT = Color.parseColor("#E8EAF0")
private val MUTED = Color.parseColor("#A0A8BA")
private val ACCENT = Color.parseColor("#6F4EF2")
private val GOOD = Color.parseColor("#4ADEA8")

class MainActivity : Activity() {

    private lateinit var title: TextView
    private lateinit var mainButton: Button
    private lateinit var detail: TextView
    private lateinit var remeasure: Button
    private lateinit var progress: TextView
    private val store by lazy { CapsStore(filesDir) }
    private var measuring = false
    private var measured = false
    private var problem: String? = null // fallo de la medicion o de permisos

    private fun dp(value: Int) = (value * resources.displayMetrics.density).toInt()

    private fun label(size: Float, color: Int) = TextView(this).apply {
        textSize = size
        setTextColor(color)
        gravity = Gravity.CENTER
    }

    override fun onCreate(savedInstanceState: Bundle?) {
        super.onCreate(savedInstanceState)
        title = label(18f, MUTED)
        mainButton = Button(this).apply {
            textSize = 20f
            isAllCaps = false
            setTextColor(Color.WHITE)
            stateListAnimator = null
            val circle = GradientDrawable().apply {
                shape = GradientDrawable.OVAL
                setColor(ACCENT)
            }
            background = RippleDrawable(ColorStateList.valueOf(0x40FFFFFF), circle, null)
        }
        detail = label(15f, MUTED)
        remeasure = Button(this).apply {
            text = "Volver a medir"
            textSize = 14f
            isAllCaps = false
            setTextColor(MUTED)
            background = RippleDrawable(ColorStateList.valueOf(0x30FFFFFF), null, null)
            setOnClickListener { withPermissions(ASK_TO_MEASURE) }
        }
        progress = label(12f, MUTED)

        val column = LinearLayout(this).apply {
            orientation = LinearLayout.VERTICAL
            gravity = Gravity.CENTER
            setPadding(dp(24), dp(24), dp(24), dp(24))
            addView(title, MATCH_PARENT, WRAP_CONTENT)
            addView(
                mainButton,
                LinearLayout.LayoutParams(dp(200), dp(200)).apply {
                    topMargin = dp(40)
                    bottomMargin = dp(32)
                },
            )
            addView(detail, MATCH_PARENT, WRAP_CONTENT)
            addView(
                remeasure,
                LinearLayout.LayoutParams(WRAP_CONTENT, dp(48)).apply { topMargin = dp(40) },
            )
            addView(progress, MATCH_PARENT, WRAP_CONTENT)
        }
        val root = ScrollView(this).apply {
            isFillViewport = true
            setBackgroundColor(BACKGROUND)
            addView(column)
            // Sin esto, Android 15 o posterior dibuja bajo las barras del sistema.
            setOnApplyWindowInsetsListener { view, insets ->
                val bars = insets.getInsets(WindowInsets.Type.systemBars())
                view.setPadding(bars.left, bars.top, bars.right, bars.bottom)
                WindowInsets.CONSUMED
            }
        }
        window.decorView.setBackgroundColor(BACKGROUND)
        setContentView(root)
    }

    override fun onStart() {
        super.onStart()
        measured = store.load() != null
        StreamService.listener = { runOnUiThread(::refresh) }
        refresh()
    }

    override fun onStop() {
        StreamService.listener = null
        super.onStop()
    }

    private fun refresh() {
        val screen = screenFor(StreamService.running, measuring, measured, StreamService.state)
        title.text = "● ${screen.title}"
        title.setTextColor(if (screen.live) GOOD else MUTED)
        mainButton.text = screen.button
        mainButton.isEnabled = screen.action != Action.NONE
        mainButton.alpha = if (mainButton.isEnabled) 1f else 0.5f
        mainButton.setOnClickListener {
            problem = null
            when (screen.action) {
                Action.MEASURE -> withPermissions(ASK_TO_MEASURE)
                Action.START -> withPermissions(ASK_TO_STREAM)
                Action.STOP -> stopService(Intent(this, StreamService::class.java))
                Action.NONE -> {}
            }
        }
        detail.text = problem ?: screen.detail
        detail.setTextColor(TEXT.takeIf { screen.live } ?: MUTED)
        remeasure.visibility = if (screen.showRemeasure) View.VISIBLE else View.GONE
        progress.visibility = if (measuring) View.VISIBLE else View.GONE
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
            problem = "Sin permiso de cámara la aplicación no puede funcionar."
            refresh()
        }
    }

    private fun proceed(request: Int) {
        if (request == ASK_TO_MEASURE || store.load() == null) {
            measure()
            return
        }
        startForegroundService(Intent(this, StreamService::class.java))
    }

    private fun measure() {
        if (measuring) return
        measuring = true
        problem = null
        progress.text = ""
        window.addFlags(WindowManager.LayoutParams.FLAG_KEEP_SCREEN_ON)
        refresh()
        thread(name = "medicion") {
            val result = runCatching {
                val caps = CameraProbe(applicationContext).run { line ->
                    Log.i(LOG_TAG, line)
                    // Solo la ultima linea: la lista entera distrae.
                    runOnUiThread { progress.text = line }
                }
                // Una medicion sin resultados no borra la anterior.
                if (caps.cameras.isNotEmpty()) store.save(caps)
                caps
            }
            runOnUiThread {
                measuring = false
                measured = store.load() != null
                window.clearFlags(WindowManager.LayoutParams.FLAG_KEEP_SCREEN_ON)
                problem = result.fold(
                    { if (it.cameras.isEmpty()) "Ningún modo funcionó." else null },
                    { "La medición falló: ${it.message}" },
                )
                result.getOrNull()?.let { describe(it).lines() }
                    ?.forEach { Log.i(LOG_TAG, it) }
                refresh()
            }
        }
    }

    private fun describe(caps: Caps): String =
        caps.cameras.joinToString("\n", prefix = "RESULTADO\n") { camera ->
            val modes = camera.modes.joinToString { "${it.width}x${it.height}@${it.fps}" }
            "${facingName(camera.facing)} (${camera.id}): $modes"
        }
}
