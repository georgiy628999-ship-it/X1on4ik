package com.x1on4ik.free

import android.content.Context
import android.content.Intent
import android.os.Build
import java.io.File

object Injector {
    private const val PKG = "com.axlebolt.standoff2"
    private const val LIB_NAME = "libX1on4ik_free.so"   // ← поменяй под своё имя

    external fun nativeInject(pkg: String, libPath: String): Int
    external fun nativeIsRunning(pkg: String): Boolean

    init { System.loadLibrary("x1on4ik_inject") }

    fun isGameRunning(): Boolean = nativeIsRunning(PKG)

    /** Инжект в уже запущенный процесс (вариант B) */
    fun injectRunning(ctx: Context, libPath: String): Boolean {
        val f = File(libPath)
        if (!f.exists()) return false
        RootUtils.disableSelinux()
        val rc = nativeInject(PKG, libPath)
        return rc == 0
    }

    /** Запуск игры с LD_PRELOAD (вариант A) */
    fun launchWithPreload(ctx: Context, libPath: String) {
        val tmp = "/data/local/tmp/$LIB_NAME"
        RootUtils.copyToTmp(libPath, tmp)
        RootUtils.shell("am force-stop $PKG")
        val intent = ctx.packageManager.getLaunchIntentForPackage(PKG)
            ?: return
        intent.addFlags(Intent.FLAG_ACTIVITY_NEW_TASK)
        // LD_PRELOAD через am start
        RootUtils.shell("LD_PRELOAD=$tmp am start -n ${intent.component?.flattenToShortString()}")
    }

    fun launchGame(ctx: Context) {
        val intent = ctx.packageManager.getLaunchIntentForPackage(PKG) ?: return
        intent.addFlags(Intent.FLAG_ACTIVITY_NEW_TASK)
        ctx.startActivity(intent)
    }
}
