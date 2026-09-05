package notsync.notsync

import android.app.Application
import android.os.Bundle
import android.util.Log
import androidx.activity.ComponentActivity
import androidx.activity.compose.setContent
import androidx.activity.enableEdgeToEdge
import androidx.compose.foundation.layout.fillMaxSize
import androidx.compose.foundation.layout.padding
import androidx.compose.material3.Scaffold
import androidx.compose.material3.Text
import androidx.compose.ui.Modifier
import notsync.notsync.ui.theme.NotSyncTheme

class Application : Application() {
    companion object {
        private const val TAG = "notsync.Application"
        init {
            Log.i(TAG, "Application started")
            System.loadLibrary("notsync")
        }
    }

    external fun doSomething()

    override fun onCreate() {
        super.onCreate()
        doSomething()
    }
}

class MainActivity : ComponentActivity() {
    override fun onCreate(savedInstanceState: Bundle?) {
        super.onCreate(savedInstanceState)
        enableEdgeToEdge()
        setContent {
            NotSyncTheme {
                Scaffold(modifier = Modifier.fillMaxSize()) { innerPadding ->
                    Text("Android", Modifier.padding(innerPadding))
                }
            }
        }
    }
}