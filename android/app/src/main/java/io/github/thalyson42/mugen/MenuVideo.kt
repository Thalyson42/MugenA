package io.github.thalyson42.mugen

import android.graphics.ImageFormat
import android.media.Image
import android.media.MediaCodec
import android.media.MediaCodecInfo
import android.media.MediaCodecList
import android.os.Build
import android.media.MediaExtractor
import android.media.MediaFormat
import android.util.Log
import java.io.File
import java.nio.ByteBuffer
import java.util.concurrent.LinkedBlockingQueue
import java.util.concurrent.ThreadPoolExecutor
import java.util.concurrent.TimeUnit

/** Muted MP4 previews. Each item decodes and advances independently of the game and UI threads. */
object MenuVideo {
    private const val TAG = "mugen-menu-video"
    private const val CODEC_POLL_US = 10_000L
    private const val FOCUSED_FRAME_US = 1_000_000L / 24
    private const val BACKGROUND_FRAME_US = 1_000_000L / 12
    private const val STALL_NS = 5_000_000_000L

    private data class Playback(val generation: Long, val file: File)

    private class Slot(val item: Int) {
        // Serializes decoder reuse for this item and releases the thread when the menu closes.
        val worker by lazy { ThreadPoolExecutor(0, 1, 5, TimeUnit.SECONDS, LinkedBlockingQueue()) }
        var requested: Playback? = null
        @Volatile var active: Playback? = null
        @Volatile var focused = false
    }

    // Indexed by TITLE_ITEM_* in title.h.
    private val slots = Array(11) { Slot(it) }
    private var folder: File? = null
    private var foreground = false

    @Synchronized
    fun setGameFolder(dir: File) {
        for (slot in slots) {
            slot.active = null
            slot.requested = null
            slot.focused = false
        }
        foreground = false
        folder = dir
    }

    @Synchronized
    fun setForeground(visible: Boolean) {
        if (foreground == visible) return
        foreground = visible
        slots.firstOrNull { it.focused }?.let(::startRequested)
        slots.filterNot { it.focused }.forEach(::startRequested)
    }

    /** Called by the title screen via JNI on the game thread. */
    @JvmStatic
    @Synchronized
    fun select(item: Int, generation: Long, relativePath: String?, focused: Boolean) {
        val slot = slots.getOrNull(item) ?: return
        slot.focused = focused
        if (slot.requested?.generation == generation) return
        val root = folder
        slot.requested = if (root != null && relativePath != null) Playback(generation, File(root, relativePath)) else null
        startRequested(slot)
    }

    private fun startRequested(slot: Slot) {
        val request = if (foreground) slot.requested else null
        // A distinct object also cancels jobs queued before a pause/resume of the same clip.
        val playback = request?.copy()
        slot.active = playback
        if (playback != null) slot.worker.execute {
            if (slot.active !== playback) return@execute
            try {
                decode(slot, playback)
            } catch (e: Exception) {
                if (slot.active === playback) {
                    Log.w(TAG, "Falha ao abrir ou decodificar ${playback.file.name}", e)
                    failed(slot.item, playback.generation)
                }
            }
        }
    }

    private fun decode(slot: Slot, playback: Playback) {
        val extractor = MediaExtractor()
        try {
            extractor.setDataSource(playback.file.absolutePath)
            val track = (0 until extractor.trackCount).firstOrNull {
                extractor.getTrackFormat(it).getString(MediaFormat.KEY_MIME)?.startsWith("video/") == true
            } ?: error("MP4 sem faixa de vídeo")
            val format = extractor.getTrackFormat(track)
            val mime = requireNotNull(format.getString(MediaFormat.KEY_MIME))
            val rotation = format.integer(MediaFormat.KEY_ROTATION, 0)
            val duration = if (format.containsKey(MediaFormat.KEY_DURATION)) format.getLong(MediaFormat.KEY_DURATION) else 0L
            val hd = format.integer(MediaFormat.KEY_WIDTH, 0) >= 1280 ||
                format.integer(MediaFormat.KEY_HEIGHT, 0) >= 720
            var standard = format.integer(MediaFormat.KEY_COLOR_STANDARD,
                if (hd) MediaFormat.COLOR_STANDARD_BT709 else MediaFormat.COLOR_STANDARD_BT601_NTSC)
            var range = format.integer(MediaFormat.KEY_COLOR_RANGE, MediaFormat.COLOR_RANGE_LIMITED)
            extractor.selectTrack(track)
            format.setInteger(MediaFormat.KEY_COLOR_FORMAT, MediaCodecInfo.CodecCapabilities.COLOR_FormatYUV420Flexible)
            // The engine rotates the CPU frame once, including clips recorded with orientation metadata.
            format.setInteger(MediaFormat.KEY_ROTATION, 0)
            if (slot.active !== playback) return
            val codec = openDecoder(mime, format)
            try {
                val info = MediaCodec.BufferInfo()
                while (slot.active === playback) {
                    var inputEnded = false
                    var outputEnded = false
                    var firstPts = Long.MIN_VALUE
                    var lastDecodedUs = 0L
                    var nextPreviewUs = 0L
                    var startedAt = 0L
                    var progress = System.nanoTime()
                    while (!outputEnded && slot.active === playback) {
                        if (!inputEnded) {
                            val index = codec.dequeueInputBuffer(0)
                            if (index >= 0) {
                                val input = requireNotNull(codec.getInputBuffer(index))
                                input.clear()
                                val length = extractor.readSampleData(input, 0)
                                if (length < 0) {
                                    codec.queueInputBuffer(index, 0, 0, 0, MediaCodec.BUFFER_FLAG_END_OF_STREAM)
                                    inputEnded = true
                                } else {
                                    codec.queueInputBuffer(index, 0, length, extractor.sampleTime, 0)
                                    extractor.advance()
                                }
                            }
                        }
                        when (val index = codec.dequeueOutputBuffer(info, CODEC_POLL_US)) {
                            MediaCodec.INFO_OUTPUT_FORMAT_CHANGED -> {
                                val output = codec.outputFormat
                                standard = output.integer(MediaFormat.KEY_COLOR_STANDARD, standard)
                                range = output.integer(MediaFormat.KEY_COLOR_RANGE, range)
                            }
                            MediaCodec.INFO_TRY_AGAIN_LATER -> {
                                check(System.nanoTime() - progress < STALL_NS) { "Decodificador sem progresso" }
                            }
                            else -> if (index >= 0) {
                                try {
                                    outputEnded = info.flags and MediaCodec.BUFFER_FLAG_END_OF_STREAM != 0
                                    if (info.size > 0 && info.flags and MediaCodec.BUFFER_FLAG_CODEC_CONFIG == 0) {
                                        val pts = info.presentationTimeUs
                                        if (firstPts == Long.MIN_VALUE) {
                                            firstPts = pts
                                            startedAt = System.nanoTime()
                                        }
                                        val elapsedUs = (pts - firstPts).coerceAtLeast(0)
                                        lastDecodedUs = maxOf(lastDecodedUs, elapsedUs)
                                        if (elapsedUs >= nextPreviewUs) {
                                            val due = startedAt + elapsedUs * 1000L
                                            if (waitUntil(slot, playback, due)) {
                                                requireNotNull(codec.getOutputImage(index)).use { frame ->
                                                    publishFrame(slot, playback, frame, rotation, standard, range)
                                                }
                                                val interval = if (slot.focused) FOCUSED_FRAME_US else BACKGROUND_FRAME_US
                                                nextPreviewUs = (elapsedUs / interval + 1) * interval
                                            }
                                        }
                                    }
                                } finally {
                                    codec.releaseOutputBuffer(index, false)
                                }
                                progress = System.nanoTime()
                            }
                        }
                    }
                    if (slot.active !== playback) break
                    check(nextPreviewUs > 0) { "MP4 sem quadros decodificáveis" }
                    val lengthUs = if (duration > lastDecodedUs) duration else lastDecodedUs + FOCUSED_FRAME_US
                    val loopEnd = startedAt + lengthUs * 1000L
                    if (!waitUntil(slot, playback, loopEnd)) break
                    extractor.seekTo(0, MediaExtractor.SEEK_TO_CLOSEST_SYNC)
                    codec.flush()
                }
            } finally {
                codec.release()
            }
        } finally {
            extractor.release()
        }
    }

    private fun openDecoder(mime: String, format: MediaFormat): MediaCodec {
        try {
            return startDecoder(MediaCodec.createDecoderByType(mime), format)
        } catch (e: MediaCodec.CodecException) {
            if (e.errorCode != MediaCodec.CodecException.ERROR_INSUFFICIENT_RESOURCE &&
                e.errorCode != MediaCodec.CodecException.ERROR_RECLAIMED) throw e
            // Some phones limit the number of hardware decoder instances.
            val software = MediaCodecList(MediaCodecList.REGULAR_CODECS).codecInfos.firstOrNull {
                val isSoftware = if (Build.VERSION.SDK_INT >= 29) it.isSoftwareOnly
                    else it.name.startsWith("OMX.google.") || it.name.startsWith("c2.android.")
                !it.isEncoder && isSoftware && it.supportedTypes.any { type -> type.equals(mime, ignoreCase = true) }
            } ?: throw e
            return startDecoder(MediaCodec.createByCodecName(software.name), format)
        }
    }

    private fun startDecoder(codec: MediaCodec, format: MediaFormat): MediaCodec {
        try {
            codec.configure(format, null, null, 0)
            codec.start()
            return codec
        } catch (e: Exception) {
            codec.release()
            throw e
        }
    }

    private fun MediaFormat.integer(key: String, fallback: Int): Int =
        if (containsKey(key)) getInteger(key) else fallback

    private fun waitUntil(slot: Slot, playback: Playback, due: Long): Boolean {
        while (slot.active === playback) {
            val remaining = due - System.nanoTime()
            if (remaining <= 0) return true
            // Keep direction changes and putting the app in the background responsive.
            val sleep = minOf(remaining, 10_000_000L)
            Thread.sleep(sleep / 1_000_000, (sleep % 1_000_000).toInt())
        }
        return false
    }

    private fun publishFrame(slot: Slot, playback: Playback, frame: Image, rotation: Int, standard: Int, range: Int) {
        check(frame.format == ImageFormat.YUV_420_888) { "Quadro YUV 4:2:0 indisponível" }
        val (y, u, v) = frame.planes
        val crop = frame.cropRect
        check(publish(slot.item, playback.generation, y.buffer.slice(), u.buffer.slice(), v.buffer.slice(),
            y.layout(), u.layout(), v.layout(), crop.left, crop.top, crop.width(), crop.height(),
            rotation, standard == MediaFormat.COLOR_STANDARD_BT709, range == MediaFormat.COLOR_RANGE_FULL, slot.focused)) {
            "Layout dos planos YUV incompatível"
        }
    }

    private fun Image.Plane.layout(): Int {
        check(rowStride in 1..0xffffff && pixelStride in 1..255)
        return (rowStride shl 8) or pixelStride
    }

    @JvmStatic
    private external fun publish(item: Int, generation: Long, y: ByteBuffer, u: ByteBuffer, v: ByteBuffer,
        yLayout: Int, uLayout: Int, vLayout: Int, left: Int, top: Int, width: Int, height: Int,
        rotation: Int, wideColor: Boolean, fullRange: Boolean, focused: Boolean): Boolean

    @JvmStatic
    private external fun failed(item: Int, generation: Long)
}
