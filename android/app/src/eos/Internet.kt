package io.github.thalyson42.mugen
internal object Internet {
    fun init(activity: android.app.Activity) {
        System.loadLibrary("EOSSDK")
        com.epicgames.mobile.eossdk.EOSSDK.init(activity)
        android.system.Os.setenv("MUGEN_EOS_DIR", activity.filesDir.absolutePath, true)
    }
}
