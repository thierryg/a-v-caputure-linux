# PipeWire architecture

PipeWire is used in two independent places:

| Class | Data | Connection |
|---|---|---|
| `PipeWireVideoStream` | Video of the portal | The restricted descriptor of the portal session |
| `PipeWireAudioCapture` | Sound | The session daemon; see [Audio capture](AUDIO_CAPTURE.md) |

PipeWire alone gives no access to the screen. The portal creates the video node after the user approved it.

## Life cycle of a video stream

```mermaid
stateDiagram-v2
  [*] --> Connecting: start(remote, node)
  Connecting --> Negotiating: param_changed(Format)
  Negotiating --> Streaming: buffers agreed
  Streaming --> Streaming: process → onFrame
  Streaming --> Negotiating: size changed
  Connecting --> Failed: error or timeout
  Negotiating --> Failed: no common format
  Streaming --> Ended: node removed → onStreamEnded
  Streaming --> Stopped: stop()
  Failed --> [*]
  Ended --> [*]
  Stopped --> [*]
```

## Buffers

The stream offers BGRx, BGRA, RGBx, and RGBA in shared memory, at a variable rate. For each buffer, the callback dequeues it, skips corrupted or empty chunks, passes a view to the sink, and queues it back. The buffer never leaves the callback; `FrameMailbox` copies the picture once.

DMA-BUF is not negotiated, so compositors use shared memory. This costs one copy per frame and avoids a dependency on EGL and on driver-specific memory layouts.

## Screens that do not change

Compositors send frames only when something changes. Two consequences:

- The encode loop repeats the last picture, so the file has a constant frame rate.
- wlroots compositors may send no first frame while the screen is static. A recording then starts with a black picture after 1.5 seconds (`FirstFrame::BlackIfStatic`). A screenshot must show the real content, so it waits and finally reports an error (`FirstFrame::Required`).

## Threads

The stream has its own `pw_thread_loop`. Stream callbacks run with the loop lock; `stop()` takes the same lock, removes the listener, and only then destroys the stream.
