// sound: plays the simulated Kobo's sound on this Mac (48 kHz stereo, from kobosound inside the simulator).
//   bin/sound          play it
//   bin/sound --mute   play nothing, only print how loud it is each second (nothing is stored in either case)
import Foundation
import AudioToolbox
setvbuf(stdout, nil, _IOLBF, 0); signal(SIGPIPE, SIG_IGN)
let mute = CommandLine.arguments.contains("--mute"), size = 4096 * 4
let l = socket(AF_INET, SOCK_STREAM, 0); var one: Int32 = 1; setsockopt(l, SOL_SOCKET, SO_REUSEADDR, &one, 4)
var a = sockaddr_in(); a.sin_family = sa_family_t(AF_INET); a.sin_port = UInt16(47001).bigEndian; a.sin_addr.s_addr = inet_addr("127.0.0.1")
guard withUnsafePointer(to: &a, { $0.withMemoryRebound(to: sockaddr.self, capacity: 1) { bind(l, $0, 16) } }) == 0, listen(l, 4) == 0 else { print("bin/sound is already running"); exit(1) }
print(mute ? "ready (measuring only, no sound)" : "ready")
let free_ = DispatchSemaphore(value: 0); var q: AudioQueueRef?; var bufs: [AudioQueueBufferRef] = []; let lock = NSLock()
if !mute {
    var f = AudioStreamBasicDescription(mSampleRate: 48000, mFormatID: kAudioFormatLinearPCM, mFormatFlags: kAudioFormatFlagIsSignedInteger | kAudioFormatFlagIsPacked, mBytesPerPacket: 4, mFramesPerPacket: 1, mBytesPerFrame: 4, mChannelsPerFrame: 2, mBitsPerChannel: 16, mReserved: 0)
    AudioQueueNewOutput(&f, { _, _, b in lock.lock(); bufs.append(b); lock.unlock(); free_.signal() }, nil, nil, nil, 0, &q)
    for _ in 0..<4 { var b: AudioQueueBufferRef?; AudioQueueAllocateBuffer(q!, UInt32(size), &b); bufs.append(b!); free_.signal() }
}
while true {
    let s = accept(l, nil, nil); if s < 0 { continue }
    var z: Int32 = 32768; setsockopt(s, SOL_SOCKET, SO_RCVBUF, &z, 4); print("the Kobo started playing")
    var next = DispatchTime.now().uptimeNanoseconds, total = 0, sum = 0.0, count = 0, late = 0, quiet = 0, last = next; var b = [UInt8](repeating: 0, count: size); if let q { AudioQueueStart(q, nil) }
    while true {
        var n = 0; while n < size { let r = b.withUnsafeMutableBytes { recv(s, $0.baseAddress! + n, size - n, 0) }; if r <= 0 { break }; n += r }
        if n == 0 { break }
        let t = DispatchTime.now().uptimeNanoseconds; if t > next + 100_000_000 { late += 1; next = t }      // the sound came too late: a gap
        b.withUnsafeBytes { p in for v in p.bindMemory(to: Int16.self).prefix(n / 2) { sum += Double(v) * Double(v); if v == 0 { quiet += 1 } } }; count += n / 2; total += n; next += UInt64(n) * 1_000_000_000 / 192_000
        if let q { free_.wait(); lock.lock(); let o = bufs.removeFirst(); lock.unlock(); memcpy(o.pointee.mAudioData, b, n); o.pointee.mAudioDataByteSize = UInt32(n); AudioQueueEnqueueBuffer(q, o, 0, nil) }
        else { let w = Int64(next) - Int64(DispatchTime.now().uptimeNanoseconds) - 100_000_000; if w > 0 { usleep(UInt32(w / 1000)) } }
        if t > last + 1_000_000_000 { print(String(format: "%6.1f s  loudness %5.0f  silent %3d%%  gaps %d", Double(total) / 192000, (sum / Double(max(1, count))).squareRoot(), quiet * 100 / max(1, count), late)); sum = 0; count = 0; quiet = 0; last = t }
    }
    close(s); print(String(format: "stopped after %.1f s, gaps %d", Double(total) / 192000, late))
}
