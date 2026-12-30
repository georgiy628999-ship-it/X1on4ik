package com.x1on4ik.free

import java.io.DataOutputStream

object RootUtils {
    fun isRooted(): Boolean = try {
        val p = ProcessBuilder("su", "-c", "id").redirectErrorStream(true).start()
        val out = p.inputStream.bufferedReader().readText()
        p.waitFor() == 0 && out.contains("uid=0")
    } catch (t: Throwable) { false }

    fun shell(cmd: String): Pair<Int, String> {
        return try {
            val p = ProcessBuilder("su").redirectErrorStream(true).start()
            DataOutputStream(p.outputStream).use { it.writeBytes("$cmd\nexit\n") }
            val out = p.inputStream.bufferedReader().readText()
            p.waitFor() to out
        } catch (t: Throwable) { -1 to (t.message ?: "") }
    }

    fun copyToTmp(src: String, dst: String): Boolean {
        val (rc, _) = shell("cp '$src' '$dst' && chmod 755 '$dst' && chown root:root '$dst'")
        return rc == 0
    }

    fun disableSelinux() {
        shell("setenforce 0")
    }

    fun deleteFile(path: String) {
        shell("rm -f '$path'")
    }

    fun isSelinuxEnforcing(): Boolean {
        val (_, out) = shell("getenforce")
        return out.trim().equals("Enforcing", ignoreCase = true)
    }
}
