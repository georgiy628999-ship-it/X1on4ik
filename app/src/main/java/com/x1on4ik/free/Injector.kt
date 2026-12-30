package com.x1on4ik.free

import android.content.Context
import android.content.Intent
import android.content.pm.PackageManager

object Injector {
    const val PKG = "com.axlebolt.standoff2"
    const val LIB_NAME = "libx1on4ik_free.so"

    external fun nativeInject(pkg: String, libPath: String): Int
    external fun nativeIsRunning(pkg: String): Boolean

    init { System.loadLibrary("x1on4ik_inject") }

    fun isGameRunning(): Boolean = nativeIsRunning(PKG)

    fun injectRunning(libPath: String): Boolean {
        RootUtils.disableSelinux()
        val rc = nativeInject(PKG, libPath)
        return rc == 0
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
