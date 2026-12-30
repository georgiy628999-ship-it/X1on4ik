package com.x1on4ik.free

import android.os.Bundle
import android.widget.Button
import android.widget.EditText
import android.widget.TextView
import androidx.appcompat.app.AppCompatActivity
import androidx.lifecycle.lifecycleScope
import kotlinx.coroutines.Dispatchers
import kotlinx.coroutines.launch
import kotlinx.coroutines.withContext
import java.io.File

class MainActivity : AppCompatActivity() {
    private lateinit var log: TextView
    private lateinit var urlInput: EditText
    private lateinit var tokenInput: EditText

    private val REPO = "owner/repo"   // ← поменяй под свой GitHub

    override fun onCreate(savedInstanceState: Bundle?) {
        super.onCreate(savedInstanceState)
        setContentView(R.layout.activity_main)

        log = findViewById(R.id.log)
        urlInput = findViewById(R.id.urlInput)
        tokenInput = findViewById(R.id.tokenInput)

        findViewById<Button>(R.id.btnInject).setOnClickListener { inject() }
        findViewById<Button>(R.id.btnLaunch).setOnClickListener {
            Injector.launchGame(this)
            appendLog("Launch SO2")
        }
    }

    private fun appendLog(s: String) {
        runOnUiThread { log.append("$s\n") }
    }

    private fun inject() {
        lifecycleScope.launch {
            val ok = withContext(Dispatchers.IO) {
                if (!RootUtils.isRooted()) { appendLog("no root"); return@withContext false }
                val url = urlInput.text.toString().ifBlank {
                    Downloader.latestReleaseAssetUrl(REPO, tokenInput.text.toString().ifBlank { null }) ?: return@withContext false
                }
                val dst = File(filesDir, "libX1on4ik_free.so")
                appendLog("Downloading $url")
                if (!Downloader.download(url, dst, tokenInput.text.toString().ifBlank { null })) {
                    appendLog("Download failed"); return@withContext false
                }
                appendLog("Downloaded ${dst.length()} bytes")
                // копируем в /data/local/tmp (нужно для dlopen в чужом процессе)
                val tmp = "/data/local/tmp/libX1on4ik_free.so"
                RootUtils.copyToTmp(dst.absolutePath, tmp)
                appendLog("Copied to $tmp")

                if (Injector.isGameRunning()) {
                    appendLog("Injecting into running SO2...")
                    Injector.injectRunning(this@MainActivity, tmp)
                } else {
                    appendLog("Launching SO2 with LD_PRELOAD...")
                    Injector.launchWithPreload(this@MainActivity, tmp)
                }
                true
            }
            appendLog(if (ok) "Done" else "Failed")
        }
    }
}
