package notsync.notsync

import android.app.Activity
import android.app.NotificationChannel
import android.app.NotificationManager
import android.app.Service
import android.content.ComponentName
import android.content.Intent
import android.content.ServiceConnection
import android.content.pm.ServiceInfo
import android.media.projection.MediaProjection
import android.media.projection.MediaProjectionManager
import android.os.Binder
import android.os.IBinder
import android.util.Log
import androidx.core.app.NotificationCompat
import java.util.concurrent.locks.ReentrantLock

class SyncServiceConnection : ServiceConnection {
    private companion object {
        private const val TAG = "SyncServiceConnection"
    }

    private @Volatile var connected = false
    var service = MediaProjectionService()
    private val lock = ReentrantLock()
    private val condition = lock.newCondition()

    fun waitUntilConnected() {
        Log.w(TAG, "Waiting for media projection service to connect")
        lock.lock()
        while (!connected) {
            condition.await()
        }
        lock.unlock()
        Log.i(TAG, "Media projection service connected")
    }

    override fun onServiceConnected(name: ComponentName?, serviceBinder: IBinder?) {
        val binder = serviceBinder as MediaProjectionServiceBinder
        service = binder.getService()

        lock.lock()
        connected = true
        condition.signalAll()
        lock.unlock()

        Log.i(TAG, "Service connected")
    }

    override fun onServiceDisconnected(name: ComponentName?) {
        connected = false
        Log.i(TAG, "Service disconnected")
    }
}

class MediaProjectionServiceBinder(val mediaProjectionService: MediaProjectionService) : Binder() {
    fun getService(): MediaProjectionService {
        return mediaProjectionService
    }
}

class MediaProjectionService : Service() {
    companion object {
        const val CHANNEL_ID = 1
        const val CHANNEL_ID_STRING = "$CHANNEL_ID"
        const val TAG = "MediaProjectionService"
    }

    val binder = MediaProjectionServiceBinder(this)
    lateinit var projection: MediaProjection

    override fun onBind(intent: Intent?): IBinder {
        return binder
    }

    override fun onStartCommand(intent: Intent?, flags: Int, startId: Int): Int {
        Log.d(TAG, "Starting service")

        intent ?: throw RuntimeException("Expected intent not to be null")

        val resultCode = intent.getIntExtra("RESULT_CODE", Activity.RESULT_CANCELED)
        val data = intent.getParcelableExtra("DATA", Intent::class.java) ?: throw Exception("Expected data not to be null")

        if (resultCode != Activity.RESULT_OK) {
            throw RuntimeException("Failed to start service")
        }

        val channel = NotificationChannel(CHANNEL_ID_STRING, "Sync Capture", NotificationManager.IMPORTANCE_DEFAULT)
        getSystemService(NotificationManager::class.java).createNotificationChannel(channel)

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

        Log.d(TAG, "Service started")
        return START_NOT_STICKY
    }
}