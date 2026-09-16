package sync.sync

import android.media.MediaCodec
import android.media.MediaCodec.BUFFER_FLAG_CODEC_CONFIG
import android.media.MediaFormat.KEY_HEIGHT
import android.media.MediaFormat.KEY_WIDTH
import android.util.Log
import java.nio.ByteBuffer

interface VideoHandler {
    fun handleConfig(buffer: ByteBuffer, offset: Int, size: Int)
    fun handleVideo(buffer: ByteBuffer, offset: Int, size: Int)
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
        while (true) {
            val outputBufferIndex = encoder.dequeueOutputBuffer(bufferInfo, -1)
            when {
                outputBufferIndex == MediaCodec.INFO_TRY_AGAIN_LATER -> {}
                outputBufferIndex == MediaCodec.INFO_OUTPUT_FORMAT_CHANGED -> {}
                outputBufferIndex >= 0 -> {
                    val encodedData = encoder.getOutputBuffer(outputBufferIndex)
                    if (encodedData == null) {
                        Log.w(TAG, "Encoded data is null")
                    } else if (bufferInfo.size == 0) {
                        Log.w(TAG, "Encoded data buffer is empty")
                    } else {
                        val size = encodedData.remaining()
                        val isConfig = bufferInfo.flags.and(BUFFER_FLAG_CODEC_CONFIG) != 0
                        if (isConfig) {
                            Log.v(TAG, "Handling config frame with $size bytes")
                            handler.handleConfig(encodedData, bufferInfo.offset, bufferInfo.size)
                        } else {
                            Log.v(TAG, "Handling video frame with $size bytes")
                            handler.handleVideo(encodedData, bufferInfo.offset, bufferInfo.size)
                        }
                    }

                    encoder.releaseOutputBuffer(outputBufferIndex, false)
                }
            }
        }
    }
}