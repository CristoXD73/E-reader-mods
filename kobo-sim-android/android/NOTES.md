# Full Android 9 in the simulator: where it stands

Run from `kobo-sim-android/` with `X=fstab.kobo bash android/run.sh 58`, then `bash build/state.sh`. run.sh still points at the scratchpad (S=, B=): change these, and the python-zig compiler path, if that is gone.

## Reached
Every system service starts, "System now ready", and the first apps launch. Boot has NOT completed.

## Blockers seen in last-boot.log
1. Settings aborts: "couldn't find an OpenGL ES implementation" (earlyInitEGL calls eglGetDisplay).
2. Keyboard and CryptKeeper: "No permission to set the priority". Likely fix: setrlimit(RLIMIT_NICE, 40) for services in a9boot.c (as Android's init does). Not tried.
3. a9boot makes device nodes from its own list: check /dev/input is in it, or touch will not work.
4. WebView relro file: permission denied in /data/misc/shared_relro (wants owner 1037).

## Drawing design (not written yet)
- Preload library in zygote (LD_PRELOAD): override eglGetDisplay to return 0, and GraphicBufferMapper importBuffer, freeBuffer, getTransportSize, lock, lockAsync, unlock, unlockAsync. Their calls go through the PLT in libui.so, so overriding should work. Handle = 1 fd + a few ints; import = dup + mmap.
- a9screen: implement IGraphicBufferProducer (seen: 2 dequeue, 9 connect; from memory, unchecked: 1 request, 6 queue, 7 cancel, 8 query, 10 disconnect) with memfd buffers. Read layer_state_t from setTransactionState (code 8), stack the layers, copy to fb0, refresh only what changed.
- Checked in libgui: QueueBufferOutput is at least 25 bytes, then FrameEventHistoryDelta at least 28 (24 + count). layer_state_t order: surface, what, x, y, z, w, h, layerStack, alpha, flags, mask, matrix16, crop16, finalCrop16, barrierHandle, reparentHandle, frameNumber64, overrideScaling, barrierGbp, relativeLayer, parentForChild, r, g, b, region(size+bytes).

## Stand-ins, not real
Screen service, sound, sound policy, sound trigger, key storage, low-memory handling. No Wi-Fi or Bluetooth chip. The simulator shows about 100 MB more free memory than the real Kobo.
