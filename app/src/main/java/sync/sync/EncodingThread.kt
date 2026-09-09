package sync.sync

import android.media.MediaCodec
import android.media.MediaCodec.BUFFER_FLAG_CODEC_CONFIG
import android.util.Log
import java.nio.ByteBuffer

interface VideoHandler {
    fun handleConfig(buffer: ByteBuffer, size: Int)
    fun handleVideo(buffer: ByteBuffer, size: Int)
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
        var buffer = ByteBuffer.allocateDirect(0)
        while (true) {
            val outputBufferIndex = encoder.dequeueOutputBuffer(bufferInfo, -1)
            when {
                outputBufferIndex == MediaCodec.INFO_TRY_AGAIN_LATER -> {}
                outputBufferIndex == MediaCodec.INFO_OUTPUT_FORMAT_CHANGED -> Log.w(TAG, "Format changed")
                outputBufferIndex >= 0 -> {
                    Log.d(TAG, "Got output buffer index $outputBufferIndex")

                    val encodedData = encoder.getOutputBuffer(outputBufferIndex)
                    if (encodedData == null) {
                        Log.w(TAG, "Encoded data is null")
                    } else if (bufferInfo.size == 0){
                        Log.w(TAG, "Encoded data buffer is empty")
                    } else {
                        if (buffer.capacity() < encodedData.capacity()) {
                            Log.w(TAG, "Reallocating output buffer to be able to hold ${encodedData.capacity()} bytes")
                            buffer = ByteBuffer.allocateDirect(encodedData.capacity())
                        }

                        val size = encodedData.remaining()
                        ByteBuffer.wrap(buffer.array()).put(encodedData)

                        val isConfig = bufferInfo.flags.and(BUFFER_FLAG_CODEC_CONFIG) != 0
                        if (isConfig) {
                            Log.d(TAG, "Handling config frame with $size bytes")
                            handler.handleConfig(buffer, size)
                        } else {
                            Log.d(TAG, "Handling video frame with $size bytes")
                            handler.handleVideo(buffer, size)
                        }
                    }

                    encoder.releaseOutputBuffer(outputBufferIndex, false)
                }
            }
        }
    }
}