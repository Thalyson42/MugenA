package io.github.thalyson42.mugen

import android.graphics.BitmapFactory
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

/** Muted MP4 and still previews. Only the selected clip is decoded, off the game and UI threads. */
object MenuVideo {
    private const val TAG = "mugen-menu-video"
    private const val CODEC_POLL_US = 10_000L
    private const val FRAME_US = 1_000_000L / 24
    private const val STALL_NS = 5_000_000_000L

    private data class Playback(val item: Int, val generation: Long, val file: File)

    private val worker = ThreadPoolExecutor(0, 1, 5, TimeUnit.SECONDS, LinkedBlockingQueue())
    private var requested: Playback? = null
    @Volatile private var active: Playback? = null
    private var folder: File? = null
    private var foreground = false

    @JvmStatic
    @Synchronized
    fun setGameFolder(dir: File) {
        active = null
        requested = null
        foreground = false
        folder = dir
    }

    @JvmStatic
    @Synchronized
    fun setForeground(visible: Boolean) {
        if (foreground == visible) return
        foreground = visible
        startRequested()
    }

    /** Called by the title screen via JNI on the game thread. */
    @JvmStatic
    @Synchronized
    fun select(item: Int, generation: Long, relativePath: String?) {
        val root = folder
        requested = if (root != null && relativePath != null) Playback(item, generation, File(root, relativePath)) else null
        startRequested()
    }

    private fun startRequested() {
        val request = if (foreground) requested else null
        // A distinct object also cancels jobs queued before a pause/resume of the same clip.
        val playback = request?.copy()
        active = playback
        if (playback != null) worker.execute {
            if (active !== playback) return@execute
            try {
                if (playback.file.extension == "mp4") decode(playback) else decodeStill(playback)
            } catch (e: Exception) {
                if (active === playback) {
                    Log.w(TAG, "Falha ao abrir ou decodificar ${playback.file.name}", e)
                    failed(playback.item, playback.generation)
                }
            }
        }
    }

    @JvmStatic private external fun publishStill(
        item: Int, generation: Long, width: Int, height: Int, pixels: IntArray
    ): Boolean

    private fun decodeStill(playback: Playback) {
        val path = playback.file.absolutePath
        val options = BitmapFactory.Options().apply { inJustDecodeBounds = true }
        BitmapFactory.decodeFile(path, options)
        val edge = maxOf(options.outWidth, options.outHeight)
        require(edge in 1..65536)
        options.inJustDecodeBounds = false
        options.inSampleSize = 1
        while (edge > 1024 * options.inSampleSize) options.inSampleSize *= 2
        if (active !== playback) return
        val bitmap = requireNotNull(BitmapFactory.decodeFile(path, options))
        try {
            if (active !== playback) return
            val w = bitmap.width
            val h = bitmap.height
            require(w in 1..1024 && h in 1..1024)
            val pixels = IntArray(w * h)
            bitmap.getPixels(pixels, 0, w, 0, 0, w, h)
            if (active === playback) check(publishStill(playback.item, playback.generation, w, h, pixels))
        } finally {
            bitmap.recycle()
        }
    }

    private fun decode(playback: Playback) {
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
            if (active !== playback) return
            val codec = openDecoder(mime, format)
            try {
                val info = MediaCodec.BufferInfo()
                while (active === playback) {
                    var inputEnded = false
                    var outputEnded = false
                    var firstPts = Long.MIN_VALUE
                    var lastDecodedUs = 0L
                    var nextPreviewUs = 0L
                    var startedAt = 0L
                    var progress = System.nanoTime()
                    while (!outputEnded && active === playback) {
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
                                            if (waitUntil(playback, due)) {
                                                requireNotNull(codec.getOutputImage(index)).use { frame ->
                                                    publishFrame(playback, frame, rotation, standard, range)
                                                }
                                                nextPreviewUs = (elapsedUs / FRAME_US + 1) * FRAME_US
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
                    if (active !== playback) break
                    check(nextPreviewUs > 0) { "MP4 sem quadros decodificáveis" }
                    val lengthUs = if (duration > lastDecodedUs) duration else lastDecodedUs + FRAME_US
                    val loopEnd = startedAt + lengthUs * 1000L
                    if (!waitUntil(playback, loopEnd)) break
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

    private fun waitUntil(playback: Playback, due: Long): Boolean {
        while (active === playback) {
            val remaining = due - System.nanoTime()
            if (remaining <= 0) return true
            // Keep direction changes and putting the app in the background responsive.
            val sleep = minOf(remaining, 10_000_000L)
            Thread.sleep(sleep / 1_000_000, (sleep % 1_000_000).toInt())
        }
        return false
    }

    private fun publishFrame(playback: Playback, frame: Image, rotation: Int, standard: Int, range: Int) {
        check(frame.format == ImageFormat.YUV_420_888) { "Quadro YUV 4:2:0 indisponível" }
        val (y, u, v) = frame.planes
        val crop = frame.cropRect
        check(publish(playback.item, playback.generation, y.buffer.slice(), u.buffer.slice(), v.buffer.slice(),
            y.layout(), u.layout(), v.layout(), crop.left, crop.top, crop.width(), crop.height(),
            rotation, standard == MediaFormat.COLOR_STANDARD_BT709, range == MediaFormat.COLOR_RANGE_FULL)) {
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
        rotation: Int, wideColor: Boolean, fullRange: Boolean): Boolean

    @JvmStatic
    private external fun failed(item: Int, generation: Long)
}
