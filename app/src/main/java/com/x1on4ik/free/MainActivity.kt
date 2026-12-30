package com.x1on4ik.free

import android.Manifest
import android.os.Build
import android.os.Bundle
import android.widget.Button
import android.widget.EditText
import android.widget.ProgressBar
import android.widget.TextView
import androidx.appcompat.app.AppCompatActivity
import androidx.core.app.ActivityCompat
import androidx.lifecycle.lifecycleScope
import kotlinx.coroutines.Dispatchers
import kotlinx.coroutines.launch
import kotlinx.coroutines.withContext
import java.io.File

class MainActivity : AppCompatActivity() {
    private lateinit var log: TextView
    private lateinit var urlInput: EditText
    private lateinit var tokenInput: EditText
    private lateinit var progress: ProgressBar

    private val prefs by lazy { getSharedPreferences("x1on4ik", MODE_PRIVATE) }
    private val REPO = "georgiy628999-ship-it/X1on4ik"

    override fun onCreate(savedInstanceState: Bundle?) {
        super.onCreate(savedInstanceState)
        setContentView(R.layout.activity_main)

        log = findViewById(R.id.log)
        urlInput = findViewById(R.id.urlInput)
        tokenInput = findViewById(R.id.tokenInput)
        progress = findViewById(R.id.progress)

        urlInput.setText(prefs.getString("url", ""))
        tokenInput.setText(prefs.getString("token", ""))

        findViewById<Button>(R.id.btnInject).setOnClickListener { startInject() }
        findViewById<Button>(R.id.btnLaunch).setOnClickListener {
            if (!Injector.isGameInstalled(this)) { appendLog("SO2 не установлен"); return@setOnClickListener }
            Injector.launchGame(this)
            appendLog("Запуск SO2...")
        }
        findViewById<Button>(R.id.btnSave).setOnClickListener {
            prefs.edit()
                .putString("url", urlInput.text.toString())
                .putString("token", tokenInput.text.toString())
                .apply()
            appendLog("Сохранено")
        }

        if (Build.VERSION.SDK_INT >= 33) {
            ActivityCompat.requestPermissions(this, arrayOf(Manifest.permission.POST_NOTIFICATIONS), 1)
        }

        appendLog("X1on4ik_free loader готов")
        appendLog("Root: ${RootUtils.isRooted()}")
        appendLog("SO2 установлен: ${Injector.isGameInstalled(this)}")
    }

    private fun appendLog(s: String) {
        runOnUiThread { log.append("$s\n") }
    }

    private fun setProgress(cur: Long, total: Long) {
        runOnUiThread {
            if (total > 0) {
                progress.max = 100
                progress.progress = ((cur * 100) / total).toInt()
            }
        }
    }

    private fun startInject() {
        lifecycleScope.launch {
            progress.progress = 0
            val ok = withContext(Dispatchers.IO) {
                if (!RootUtils.isRooted()) { appendLog("Нет root"); return@withContext false }
                if (!Injector.isGameInstalled(this@MainActivity)) {
                    appendLog("Standoff 2 не установлен"); return@withContext false
                }

                val token = tokenInput.text.toString().ifBlank { null }
                val url = urlInput.text.toString().ifBlank {
                    appendLog("URL пуст — ищу последний релиз в $REPO")
                    Downloader.latestReleaseAssetUrl(REPO, token) ?: run {
                        appendLog("Не нашёл asset в релизах"); return@withContext false
                    }
                }

                appendLog("Скачивание: $url")
                val dst = File(filesDir, Injector.LIB_NAME)
                if (!Downloader.download(url, dst, token) { c, t -> setProgress(c, t) }) {
                    appendLog("Скачивание не удалось"); return@withContext false
                }
                appendLog("Скачано ${dst.length()} байт")

                val tmp = "/data/local/tmp/${Injector.LIB_NAME}"
                if (!RootUtils.copyToTmp(dst.absolutePath, tmp)) {
                    appendLog("Не удалось скопировать в $tmp"); return@withContext false
                }
                appendLog("Скопировано в $tmp")

                if (Injector.isGameRunning()) {
                    appendLog("SO2 запущен — инжект через ptrace")
                    if (Injector.injectRunning(tmp)) appendLog("Инжект успешен")
                    else { appendLog("Инжект не удался"); return@withContext false }
                } else {
                    appendLog("SO2 не запущен — запуск с LD_PRELOAD")
                    if (Injector.launchWithPreload(this@MainActivity, tmp)) appendLog("Запущено с LD_PRELOAD")
                    else { appendLog("Запуск не удался"); return@withContext false }
                }
                true
            }
            appendLog(if (ok) "Готово" else "Ошибка")
        }
    }
}
