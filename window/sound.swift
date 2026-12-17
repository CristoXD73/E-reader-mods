// sound: plays the simulated Kobo's sound on this Mac (48 kHz stereo, from kobosound inside the simulator).
//   bin/sound          play it
//   bin/sound --mute   play nothing, only print how loud it is each second (nothing is stored in either case)
// The sound arrives just in time and sometimes late. An AudioQueue then drops everything that follows as "too late" (silence for good), so this keeps
// its own reserve: playing starts with 0.3 s in hand, and after running dry it collects 0.3 s again.
import Foundation
import AVFoundation
setvbuf(stdout, nil, _IOLBF, 0); signal(SIGPIPE, SIG_IGN)
let mute = CommandLine.arguments.contains("--mute"), port = UInt16(CommandLine.arguments.last.flatMap { Int($0) } ?? 47001)
let l = socket(AF_INET, SOCK_STREAM, 0); var one: Int32 = 1; setsockopt(l, SOL_SOCKET, SO_REUSEADDR, &one, 4)
var a = sockaddr_in(); a.sin_family = sa_family_t(AF_INET); a.sin_port = port.bigEndian; a.sin_addr.s_addr = inet_addr("127.0.0.1")
guard withUnsafePointer(to: &a, { $0.withMemoryRebound(to: sockaddr.self, capacity: 1) { bind(l, $0, 16) } }) == 0, listen(l, 4) == 0 else { print("bin/sound is already running"); exit(1) }

let cap = 48000 * 2, ring = UnsafeMutablePointer<Int16>.allocate(capacity: cap * 2)     // 2 s, in frames
var head = 0, tail = 0, filling = true, ended = false, dry = 0, outPeak = 0; let start = 14400, full = 28800
var lk = os_unfair_lock()
let fmt = AVAudioFormat(standardFormatWithSampleRate: 48000, channels: 2)!
let engine = AVAudioEngine()
let node = AVAudioSourceNode(format: fmt) { _, _, frames, list in
    let o = UnsafeMutableAudioBufferListPointer(list), L = o[0].mData!.assumingMemoryBound(to: Float.self), R = o[1].mData!.assumingMemoryBound(to: Float.self), n = Int(frames)
    os_unfair_lock_lock(&lk)
    if filling && (head - tail >= start || (ended && head > tail)) { filling = false }
    for i in 0..<n {
        if filling || tail >= head { if !filling { filling = true; if !ended { dry += 1 } }; L[i] = 0; R[i] = 0; continue }
        let k = (tail % cap) * 2; tail += 1; outPeak = max(outPeak, abs(Int(ring[k]))); L[i] = Float(ring[k]) / 32768; R[i] = Float(ring[k + 1]) / 32768
    }
    os_unfair_lock_unlock(&lk); return noErr
}
if !mute { engine.attach(node); engine.connect(node, to: engine.mainMixerNode, format: fmt); engine.prepare() }
// Another loudspeaker or headphones were chosen: start again on the new one.
let watch = NotificationCenter.default.addObserver(forName: .AVAudioEngineConfigurationChange, object: engine, queue: nil) { _ in try? engine.start() }
print(mute ? "ready (measuring only, no sound)" : "ready")
while true {
    let s = accept(l, nil, nil); if s < 0 { continue }
    var z: Int32 = 32768; setsockopt(s, SOL_SOCKET, SO_RCVBUF, &z, 4); print("the Kobo started playing")
    os_unfair_lock_lock(&lk); head = 0; tail = 0; filling = true; ended = false; dry = 0; outPeak = 0; os_unfair_lock_unlock(&lk)
    if !mute { do { try engine.start() } catch { print("the Mac refuses to play: \(error)") } }
    var b = [Int16](repeating: 0, count: 2048), total = 0, sum = 0.0, count = 0, peak = 0, last = DispatchTime.now().uptimeNanoseconds, next = last
    while true {
        var n = 0; while n < 4096 { let r = b.withUnsafeMutableBytes { recv(s, $0.baseAddress! + n, 4096 - n, 0) }; if r <= 0 { break }; n += r }
        let f = n / 4; if f == 0 { break }
        for i in 0..<(f * 2) { let v = Int(b[i]); sum += Double(v * v); peak = max(peak, abs(v)) }; count += f * 2; total += f
        if mute { let t = DispatchTime.now().uptimeNanoseconds; if t > next { if total > f { dry += 1 }; next = t + 300_000_000 }; next += UInt64(f) * 1_000_000_000 / 48000; if next > t + 500_000_000 { usleep(UInt32((next - t - 500_000_000) / 1000)) }; outPeak = 0 }
        else {
            while true { os_unfair_lock_lock(&lk); let room = head - tail < full; os_unfair_lock_unlock(&lk); if room { break }; usleep(3000) }
            os_unfair_lock_lock(&lk); for i in 0..<f { let k = (head % cap) * 2; ring[k] = b[2 * i]; ring[k + 1] = b[2 * i + 1]; head += 1 }; os_unfair_lock_unlock(&lk)
        }
        let t = DispatchTime.now().uptimeNanoseconds
        if t > last + 1_000_000_000 { os_unfair_lock_lock(&lk); let o = outPeak, d = dry, r = head - tail; outPeak = 0; os_unfair_lock_unlock(&lk)
            print(String(format: "%6.1f s  loudness %5.0f  peak from the Kobo %5d  out of the Mac %5d  reserve %4d ms  hiccups %d", Double(total) / 48000, (sum / Double(max(1, count))).squareRoot(), peak, o, r / 48, d)); sum = 0; count = 0; peak = 0; last = t }
    }
    close(s); os_unfair_lock_lock(&lk); ended = true; os_unfair_lock_unlock(&lk); if !mute { usleep(700_000); engine.pause() }
    print(String(format: "stopped after %.1f s, hiccups %d", Double(total) / 48000, dry))
}
