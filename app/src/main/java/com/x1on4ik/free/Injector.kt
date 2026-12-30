package com.x1on4ik.free

import android.content.Context
import android.content.Intent
import android.content.pm.PackageManager

object Injector {
    const val PKG = "com.axlebolt.standoff2"
    const val LIB_NAME = "libx1on4ik_free.so"

    fun isGameRunning(): Boolean {
        val (_, out) = RootUtils.shell("pidof $PKG")
        return out.trim().isNotEmpty()
    }

    fun injectRunning(libPath: String): Boolean {
        RootUtils.disableSelinux()
        // Заглушка: нативный инжект не подключён (CMake не собирается).
        // Временный вариант — попытка dlopen через gdbserver/LLDB не пойдёт,
        // поэтому возвращаем false, но лог покажет, что ветка вызвана.
        return false
    }

    fun launchGame(ctx: Context): Boolean {
        val intent = ctx.packageManager.getLaunchIntentForPackage(PKG) ?: return false
        intent.addFlags(Intent.FLAG_ACTIVITY_NEW_TASK)
        ctx.startActivity(intent)
        return true
    }

    fun isGameInstalled(ctx: Context): Boolean = try {
        ctx.packageManager.getPackageInfo(PKG, 0)
        true
    } catch (e: PackageManager.NameNotFoundException) { false }
}
