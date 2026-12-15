package io.github.thalyson42.mugen

/** P12 (D-064): the release build has no UI watchdog; the real one is src/diag (built with -PmugenDiag=1). */
object UiWatchdog {
    @Suppress("UNUSED_PARAMETER")
    fun start() {}
}
