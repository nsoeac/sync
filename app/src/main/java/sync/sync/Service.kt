package sync.sync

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
import kotlinx.coroutines.flow.MutableStateFlow

class ProjectionServiceBinder(val service: ProjectionService) : Binder()

class ProjectionServiceConnection(
    val onServiceConnected: () -> Unit
) : ServiceConnection {
    private companion object {
        const val TAG = "ProjectionServiceConnection"
    }

    var connected = MutableStateFlow(false)
    var service = ProjectionService()

    override fun onServiceConnected(name: ComponentName?, serviceBinder: IBinder?) {
        val binder = serviceBinder as ProjectionServiceBinder
        service = binder.service
        connected.value = true
        Log.i(TAG, "Service connected")

        onServiceConnected()
    }

    override fun onServiceDisconnected(name: ComponentName?) {
        connected.value = false
        Log.i(TAG, "Service disconnected")
    }
}

class ProjectionService : Service() {
    private companion object {
        const val CHANNEL_ID = 1
        const val CHANNEL_ID_STRING = "1"
        const val TAG = "ProjectionService"
    }

    lateinit var projection: MediaProjection
    private val binder = ProjectionServiceBinder(this)

    override fun onBind(intent: Intent?): IBinder {
        return binder
    }

    override fun onStartCommand(intent: Intent?, flags: Int, startId: Int): Int {
        Log.i(TAG, "Service starting")

        if (intent == null) {
            throw RuntimeException("Unexpected missing intent")
        }

        val resultCode = intent.getIntExtra("RESULT_CODE", Activity.RESULT_CANCELED)
        if (resultCode != Activity.RESULT_OK) {
            throw RuntimeException("Unexpected resultCode $resultCode")
        }
        val data = intent.getParcelableExtra("DATA", Intent::class.java) ?: throw RuntimeException("Unexpected null data")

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

        Log.i("Media Projection Service", "Service started")

        return START_NOT_STICKY
    }
}