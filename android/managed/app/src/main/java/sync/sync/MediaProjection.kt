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

class SyncMediaProjection(
    val onServiceConnectedCallback: () -> Unit,
    val onServiceDisconnectedCallback: () -> Unit,
) {
    private companion object {
        const val TAG = "SyncMediaProjection"
    }

    val serviceConnection = MediaProjectionServiceConnection({ onServiceConnected() }, { onServiceDisconnected() })
    val serviceCallback = MediaProjectionCallback()

    private var isServiceConnected = false

    private fun onServiceConnected() {
        Log.v(TAG, "onServiceConnected")
        isServiceConnected = true
        onServiceConnectedCallback()
    }

    private fun onServiceDisconnected() {
        Log.v(TAG, "onServiceDisconnected")
        isServiceConnected = false
        onServiceDisconnectedCallback()
    }

    fun getProjection(): MediaProjection {
        Log.v(TAG, "getProjection")

        if (!isServiceConnected) {
            Log.e(TAG, "Getting projection while service is not connected")
        }

        return serviceConnection.getProjection()
    }

    fun stop() {
        Log.v(TAG, "stop")

        serviceConnection.stop()
    }
}

class MediaProjectionServiceBinder(val service: MediaProjectionService) : Binder()

class MediaProjectionServiceConnection(
    val onServiceConnectedCallback: () -> Unit,
    val onServiceDisconnectedCallback: () -> Unit
) : ServiceConnection {
    companion object {
        const val TAG = "MediaProjectionServiceConnection"
    }

    var service: MediaProjectionService? = null

    fun getProjection(): MediaProjection {
        return service!!.projection!!
    }

    fun stop() {
        service!!.stop()
    }

    override fun onServiceConnected(name: ComponentName?, serviceBinder: IBinder?) {
        Log.v(TAG, "onServiceConnected")

        val binder = serviceBinder as MediaProjectionServiceBinder
        service = binder.service

        onServiceConnectedCallback()
    }

    override fun onServiceDisconnected(name: ComponentName?) {
        Log.v(TAG, "onServiceDisconnected")
        onServiceDisconnectedCallback()
    }

    override fun onBindingDied(name: ComponentName?) {
        Log.v(TAG, "onBindingDied")
        onServiceDisconnectedCallback()
    }

    override fun onNullBinding(name: ComponentName?) {
        Log.v(TAG, "onNullBinding")
        onServiceDisconnectedCallback()
    }
}

class MediaProjectionCallback : MediaProjection.Callback()

class MediaProjectionService : Service() {
    companion object {
        const val CHANNEL_ID = 1
        const val CHANNEL_ID_STRING = "1"
        const val TAG = "MediaProjectionService"
    }

    var projection: MediaProjection? = null
    private val binder = MediaProjectionServiceBinder(this)

    fun stop() {
        Log.v(TAG, "stop")

        assert(projection != null)

        stopForeground(STOP_FOREGROUND_REMOVE)
        stopSelf()

        projection?.stop()
        projection = null
    }

    override fun onBind(intent: Intent?): IBinder {
        return binder
    }

    override fun onDestroy() {
        Log.i(TAG, "onDestroy")
        super.onDestroy()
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