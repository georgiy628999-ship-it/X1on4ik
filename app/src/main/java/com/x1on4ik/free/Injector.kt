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

    fun launchWithPreload(ctx: Context, libPath: String): Boolean {
        val tmp = "/data/local/tmp/$LIB_NAME"
        if (!RootUtils.copyToTmp(libPath, tmp)) return false
        RootUtils.shell("chmod 755 $tmp")
        RootUtils.shell("chown root:root $tmp")
        RootUtils.shell("am force-stop $PKG")
        Thread.sleep(500)

        val intent = ctx.packageManager.getLaunchIntentForPackage(PKG) ?: return false
        val comp = intent.component?.flattenToShortString() ?: return false

        val (rc, out) = RootUtils.shell(
            "LD_PRELOAD=$tmp am start -n $comp --user 0"
        )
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
