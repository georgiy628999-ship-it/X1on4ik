package com.x1on4ik.free

import okhttp3.OkHttpClient
import okhttp3.Request
import java.io.File
import java.util.concurrent.TimeUnit

object Downloader {
    private val client = OkHttpClient.Builder()
        .connectTimeout(30, TimeUnit.SECONDS)
        .readTimeout(60, TimeUnit.SECONDS)
        .build()

    /** GitHub Releases API: https://api.github.com/repos/OWNER/REPO/releases/latest */
    fun latestReleaseAssetUrl(repo: String, token: String? = null): String? {
        val req = Request.Builder()
            .url("https://api.github.com/repos/$repo/releases/latest")
            .apply { if (token != null) header("Authorization", "Bearer $token") }
            .build()
        client.newCall(req).execute().use { resp ->
            if (!resp.isSuccessful) return null
            val body = resp.body?.string() ?: return null
            // простой парс без Gson
            val re = Regex("\"browser_download_url\"\\s*:\\s*\"([^\"]+)\"")
            return re.find(body)?.groupValues?.get(1)
        }
    }

    /** Прямая ссылка на raw-файл */
    fun download(url: String, dest: File, token: String? = null): Boolean {
        val req = Request.Builder().url(url)
            .apply { if (token != null) header("Authorization", "Bearer $token") }
            .build()
        client.newCall(req).execute().use { resp ->
            if (!resp.isSuccessful) return false
            dest.outputStream().use { out -> resp.body?.byteStream()?.copyTo(out) }
            return true
        }
    }
}
