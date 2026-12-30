package com.x1on4ik.free

import okhttp3.OkHttpClient
import okhttp3.Request
import java.io.File
import java.util.concurrent.TimeUnit

object Downloader {
    private val client = OkHttpClient.Builder()
        .connectTimeout(30, TimeUnit.SECONDS)
        .readTimeout(120, TimeUnit.SECONDS)
        .followRedirects(true)
        .followSslRedirects(true)
        .build()

    fun latestReleaseAssetUrl(repo: String, token: String? = null): String? {
        val req = Request.Builder()
            .url("https://api.github.com/repos/$repo/releases/latest")
            .header("Accept", "application/vnd.github+json")
            .apply { if (!token.isNullOrBlank()) header("Authorization", "Bearer $token") }
            .build()
        client.newCall(req).execute().use { resp ->
            if (!resp.isSuccessful) return null
            val body = resp.body?.string() ?: return null
            val assetRe = Regex("\"browser_download_url\"\\s*:\\s*\"([^\"]+\\.so)\"")
            return assetRe.find(body)?.groupValues?.get(1)
        }
    }

    fun download(
        url: String,
        dest: File,
        token: String? = null,
        onProgress: ((Long, Long) -> Unit)? = null
    ): Boolean {
        val req = Request.Builder().url(url)
            .apply { if (!token.isNullOrBlank()) header("Authorization", "Bearer $token") }
            .build()
        client.newCall(req).execute().use { resp ->
            if (!resp.isSuccessful) return false
            val body = resp.body ?: return false
            val total = body.contentLength()
            var done = 0L
            dest.parentFile?.mkdirs()
            dest.outputStream().use { out ->
                val buf = ByteArray(64 * 1024)
                val input = body.byteStream()
                while (true) {
                    val n = input.read(buf)
                    if (n <= 0) break
                    out.write(buf, 0, n)
                    done += n
                    onProgress?.invoke(done, total)
                }
            }
            return dest.length() > 0
        }
    }
}
