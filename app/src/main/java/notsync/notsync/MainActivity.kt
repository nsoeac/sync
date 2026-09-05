package notsync.notsync

import android.os.Bundle
import androidx.activity.ComponentActivity
import androidx.activity.compose.setContent
import androidx.activity.enableEdgeToEdge
import androidx.compose.foundation.layout.fillMaxSize
import androidx.compose.foundation.layout.padding
import androidx.compose.material3.Scaffold
import androidx.compose.material3.Text
import androidx.compose.runtime.Composable
import androidx.compose.ui.Modifier
import androidx.compose.ui.tooling.preview.Preview
import notsync.notsync.ui.theme.NotSyncTheme

class MainActivity : ComponentActivity() {
    companion object {
        init {
            System.loadLibrary("notsync")
        }
    }

    external fun doSomething()

    override fun onCreate(savedInstanceState: Bundle?) {
        doSomething()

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