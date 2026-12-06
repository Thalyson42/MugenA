package io.github.thalyson42.mugen

import android.app.Activity
import android.content.BroadcastReceiver
import android.content.Context
import android.content.Intent
import android.content.IntentFilter
import android.media.AudioAttributes
import android.media.AudioFocusRequest
import android.media.AudioManager
import android.os.Build
import android.util.Log
import android.widget.Toast

/**
 * P13b (D-069): audio focus. Asks Android for the focus while the game is in the foreground; when the system takes it (a call,
 * another app's sound) or the headphones are unplugged, tells the engine to pause its audio ([Native.setAudioFocus]); when the
 * focus comes back, or the game comes to the foreground again, the audio resumes. Ducking is left to the system. Stays out of the
 * touch overlay and the input code on purpose.
 */
object AudioFocusGuard {
    private const val TAG = "mugen-life"
    private var request: AudioFocusRequest? = null
    private var noisy: BroadcastReceiver? = null

    private val listener = AudioManager.OnAudioFocusChangeListener { change ->
        Log.i(TAG, "audio focus change=$change")
        when (change) {
            AudioManager.AUDIOFOCUS_GAIN -> Native.setAudioFocus(true)
            AudioManager.AUDIOFOCUS_LOSS, AudioManager.AUDIOFOCUS_LOSS_TRANSIENT -> Native.setAudioFocus(false)
            else -> {}      // AUDIOFOCUS_LOSS_TRANSIENT_CAN_DUCK: the system lowers the volume by itself
        }
    }

    /** Call from onResume: asks for the focus (again) and listens for the headphones being unplugged. */
    fun onResume(act: Activity) {
        val am = act.getSystemService(Context.AUDIO_SERVICE) as? AudioManager ?: return
        val granted = try {
            if (Build.VERSION.SDK_INT >= 26) {
                val r = request ?: AudioFocusRequest.Builder(AudioManager.AUDIOFOCUS_GAIN)
                    .setAudioAttributes(AudioAttributes.Builder().setUsage(AudioAttributes.USAGE_GAME).setContentType(AudioAttributes.CONTENT_TYPE_MUSIC).build())
                    .setOnAudioFocusChangeListener(listener)
                    .build().also { request = it }
                am.requestAudioFocus(r)
            } else {
                @Suppress("DEPRECATION")
                am.requestAudioFocus(listener, AudioManager.STREAM_MUSIC, AudioManager.AUDIOFOCUS_GAIN)
            }
        } catch (e: Exception) {
            Log.w(TAG, "requestAudioFocus failed: $e")
            AudioManager.AUDIOFOCUS_REQUEST_GRANTED     // never silence the game because of an error here
        }
        Native.setAudioFocus(granted != AudioManager.AUDIOFOCUS_REQUEST_FAILED)
        Log.i(TAG, "audio focus requested result=$granted")
        if (noisy == null) {
            val r = object : BroadcastReceiver() {
                override fun onReceive(c: Context, i: Intent) {
                    Log.i(TAG, "audio becoming noisy (headphones unplugged)")
                    Native.setAudioFocus(false)
                    Toast.makeText(c, "Áudio pausado (fone desconectado). Volte ao app para continuar.", Toast.LENGTH_LONG).show()
                }
            }
            try {
                act.applicationContext.registerReceiver(r, IntentFilter(AudioManager.ACTION_AUDIO_BECOMING_NOISY))
                noisy = r
            } catch (e: Exception) {
                Log.w(TAG, "noisy receiver failed: $e")
            }
        }
    }

    /** Call from onDestroy: gives the focus back and stops listening. */
    fun onDestroy(act: Activity) {
        try {
            val am = act.getSystemService(Context.AUDIO_SERVICE) as? AudioManager
            if (Build.VERSION.SDK_INT >= 26) {
                request?.let { am?.abandonAudioFocusRequest(it) }
            } else {
                @Suppress("DEPRECATION")
                am?.abandonAudioFocus(listener)
            }
            noisy?.let { act.applicationContext.unregisterReceiver(it) }
        } catch (e: Exception) {
            Log.w(TAG, "audio focus cleanup failed: $e")
        }
        noisy = null
        request = null
        Native.setAudioFocus(true)
    }
}
