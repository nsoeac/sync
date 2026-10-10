package sync.sync

import android.app.Activity
import android.app.NotificationChannel
import android.app.NotificationManager
import android.app.Service
import android.content.ComponentName
import android.content.Intent
import android.content.ServiceConnection
import android.content.pm.ServiceInfo
import android.graphics.Rect
import android.hardware.display.VirtualDisplay
import android.media.MediaCodec
import android.media.MediaCodec.BUFFER_FLAG_CODEC_CONFIG
import android.media.MediaCodecInfo
import android.media.MediaFormat
import android.media.projection.MediaProjection
import android.media.projection.MediaProjectionManager
import android.os.Binder
import android.os.IBinder
import android.util.Log
import android.view.Surface
import androidx.core.app.NotificationCompat
import java.nio.ByteBuffer

interface VideoHandler {
    fun handleConfig(buffer: ByteBuffer, offset: Int, size: Int)
    fun handleVideo(buffer: ByteBuffer, offset: Int, size: Int)
}

class MediaProjectionServiceBinder(val service: MediaProjectionService) : Binder()

class MediaProjectionService : Service() {
    companion object {
        const val CHANNEL_ID = 1
        const val CHANNEL_ID_STRING = "1"
        const val TAG = "MediaProjectionService"
    }

    val binder = MediaProjectionServiceBinder(this)

    override fun onBind(intent: Intent?): IBinder {
        Log.v(TAG, "onBind")
        return binder
    }

    var projection: MediaProjection? = null

    override fun onDestroy() {
        Log.v(TAG, "onDestroy")
        super.onDestroy()
    }

    override fun onStartCommand(intent: Intent?, flags: Int, startId: Int): Int {
        Log.v(TAG, "onStartCommand")

        if (intent == null) {
            throw RuntimeException("Missing intent")
        }

        val resultCode = intent.getIntExtra("RESULT_CODE", Activity.RESULT_CANCELED)

        if (resultCode != Activity.RESULT_OK) {
            throw RuntimeException("Unexpected result code $resultCode")
        }

        val data = intent.getParcelableExtra("DATA", Intent::class.java) ?: throw RuntimeException("Missing DATA")
        val channel = NotificationChannel(CHANNEL_ID_STRING, "Sync Capture", NotificationManager.IMPORTANCE_DEFAULT)
        val manager = getSystemService(NotificationManager::class.java) ?: throw RuntimeException("Missing Notification Manager")
        manager.createNotificationChannel(channel)
        val notification = NotificationCompat.Builder(this, CHANNEL_ID_STRING)
            .setContentTitle("Capturing screen")
            .setContentText("Capturing screen")
            .setSmallIcon(R.drawable.ic_launcher_foreground)
            .setPriority(NotificationCompat.PRIORITY_LOW)
            .setChannelId(CHANNEL_ID_STRING)
            .build()
        startForeground(CHANNEL_ID, notification, ServiceInfo.FOREGROUND_SERVICE_TYPE_MEDIA_PROJECTION)
        val projectionManager = getSystemService(MEDIA_PROJECTION_SERVICE) as MediaProjectionManager
        projection = projectionManager.getMediaProjection(resultCode, data) ?: throw Exception("Failed to get media projection")

        return START_NOT_STICKY
    }
}

class MediaProjectionServiceConnection(
    val onConnected: () -> Unit,
    val onDisconnected: () -> Unit
) : ServiceConnection {
    var service: MediaProjectionService? = null

    override fun onServiceConnected(name: ComponentName?, serviceBinder: IBinder?) {
        val binder = serviceBinder as MediaProjectionServiceBinder
        service = binder.service

        onConnected()
    }

    override fun onServiceDisconnected(name: ComponentName?) {
        onDisconnected()
    }
}

class EncodingThread(
    val encoder: MediaCodec,
    val handler: VideoHandler
) : Thread() {
    companion object {
        const val TAG = "EncodingThread"
    }

    override fun run() {
        val bufferInfo = MediaCodec.BufferInfo()
        try {
            while (true) {
                val outputBufferIndex = encoder.dequeueOutputBuffer(bufferInfo, -1)
                when {
                    outputBufferIndex == MediaCodec.INFO_TRY_AGAIN_LATER -> {}
                    outputBufferIndex == MediaCodec.INFO_OUTPUT_FORMAT_CHANGED -> {}
                    outputBufferIndex >= 0 -> {
                        val encodedData = encoder.getOutputBuffer(outputBufferIndex)
                        if (encodedData != null) {
                            val isConfig = bufferInfo.flags.and(BUFFER_FLAG_CODEC_CONFIG) != 0
                            if (isConfig) {
                                handler.handleConfig(encodedData, bufferInfo.offset, bufferInfo.size)
                            } else {
                                handler.handleVideo(encodedData, bufferInfo.offset, bufferInfo.size)
                            }
                        } else {
                            Log.d(TAG, "Null encoded data")
                        }
                        encoder.releaseOutputBuffer(outputBufferIndex, false)
                    }
                }
            }
        } catch (exception: IllegalStateException) {
            Log.v(TAG, "IllegalStateException encountered on encoding thread (assuming finished): $exception")
        }
    }
}

class VirtualDisplayCallback : VirtualDisplay.Callback()
class MediaProjectionCallback : MediaProjection.Callback()

class MediaProjectionState(
    val projection: MediaProjection,
    videoHandler: VideoHandler,
    bounds: Rect,
    dpi: Int
) {
    companion object {
        const val TAG = "MediaProjectionState"
    }

    val serviceCallback = MediaProjectionCallback()
    val encoder: MediaCodec
    val surface: Surface
    val encodingThread: EncodingThread

    init {
        Log.v(TAG, "init")
        encoder = MediaCodec.createEncoderByType(MediaFormat.MIMETYPE_VIDEO_HEVC)
        val format = MediaFormat.createVideoFormat(MediaFormat.MIMETYPE_VIDEO_HEVC, bounds.width(), bounds.height()).apply {
            setInteger(MediaFormat.KEY_COLOR_FORMAT, MediaCodecInfo.CodecCapabilities.COLOR_FormatSurface)
            setInteger(MediaFormat.KEY_BIT_RATE, 5_000_000)
            setInteger(MediaFormat.KEY_FRAME_RATE, 60)
            setInteger(MediaFormat.KEY_I_FRAME_INTERVAL, 1)
            setInteger(MediaFormat.KEY_INTRA_REFRESH_PERIOD, 120)
            setInteger(MediaFormat.KEY_LATENCY, 0)
        }
        encoder.configure(format, null, null, MediaCodec.CONFIGURE_FLAG_ENCODE)
        surface = encoder.createInputSurface()
        encodingThread = EncodingThread(encoder, videoHandler)
        encoder.start()
        projection.registerCallback(serviceCallback, null)
        projection.createVirtualDisplay("Screen", bounds.width(), bounds.height(), dpi, 0, surface, VirtualDisplayCallback(), null) ?: throw Exception("Failed to create virtual display")
        encodingThread.start()
    }

    fun stop() {
        Log.v(TAG, "stop")
        encoder.stop()
        encoder.release()
        encodingThread.join()
        surface.release()
        projection.stop()
    }
}