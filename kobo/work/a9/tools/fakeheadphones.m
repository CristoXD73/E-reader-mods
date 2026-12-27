// fakeheadphones: this Mac poses as Bluetooth headphones (A2DP sink) so the Kobo's sound can be tested without real ones.
// It publishes an "Audio Sink" service, answers the Kobo's AVDTP questions (one SBC sink), and reads the audio packets:
// every second it prints how much arrived and how loud it is (SBC scale factors: 0 = silence). The SBC stream is saved for a closer look.
// Build: clang -fobjc-arc -framework Foundation -framework IOBluetooth -o fakeheadphones fakeheadphones.m
// Run: ./fakeheadphones [file.sbc]     (Ctrl-C ends it and takes the service away)
#import <Foundation/Foundation.h>
#import <IOBluetooth/IOBluetooth.h>
#import <CoreBluetooth/CoreBluetooth.h>
#include <signal.h>

static FILE *sbcout;
static void say(NSString *f, ...) { va_list a; va_start(a, f); NSString *s = [[NSString alloc] initWithFormat:f arguments:a]; va_end(a);
    NSDateFormatter *d = [NSDateFormatter new]; d.dateFormat = @"HH:mm:ss"; printf("%s %s\n", [[d stringFromDate:[NSDate date]] UTF8String], s.UTF8String); fflush(stdout); }
static NSDictionary *u16(int v) { return @{@"DataElementType": @1, @"DataElementSize": @2, @"DataElementValue": @(v)}; }
static NSData *uuid(int v) { uint8_t b[2] = {v >> 8, v & 255}; return [NSData dataWithBytes:b length:2]; }

@interface Sink : NSObject <IOBluetoothL2CAPChannelDelegate>
@property IOBluetoothL2CAPChannel *sig, *media;
@property NSData *config;
@end

@implementation Sink {
    long pkts, bytes, frames, sfsum, sfn, lost; int lastseq; int rate, mode, bitpool, blocks, subbands, alloc;
}
- (void)opened:(IOBluetoothUserNotification *)n channel:(IOBluetoothL2CAPChannel *)ch {
    NSString *who = ch.device.name ?: ch.device.addressString;
    if (self.sig && self.config && !self.media && [self.sig.device isEqual:ch.device]) { self.media = ch; say(@"%@: audio channel open (MTU %d)", who, ch.incomingMTU); }   // after OPEN: the second channel carries the sound
    else { self.sig = ch; self.media = nil; self.config = nil; say(@"%@: connected, control channel open (MTU %d)", who, ch.incomingMTU); }
    [ch setDelegate:self];
}
- (void)l2capChannelClosed:(IOBluetoothL2CAPChannel *)ch {
    if (ch == self.media) { self.media = nil; say(@"audio channel closed"); }
    if (ch == self.sig) { self.sig = nil; self.media = nil; self.config = nil; say(@"disconnected"); }
}
- (void)l2capChannelData:(IOBluetoothL2CAPChannel *)ch data:(void *)p length:(size_t)n {
    if (ch == self.media) [self audio:p length:n]; else [self signal:p length:n channel:ch];
}
static const char *SIG[] = {"?", "DISCOVER", "GET_CAPABILITIES", "SET_CONFIGURATION", "GET_CONFIGURATION", "RECONFIGURE", "OPEN", "START", "CLOSE", "SUSPEND", "ABORT", "SECURITY_CONTROL", "GET_ALL_CAPABILITIES", "DELAYREPORT"};
- (void)signal:(uint8_t *)p length:(size_t)n channel:(IOBluetoothL2CAPChannel *)ch {
    if (n < 2) return; int label = p[0] >> 4, ptype = (p[0] >> 2) & 3, mtype = p[0] & 3, id = p[1] & 0x3f;
    if (ptype != 0 || mtype != 0) { say(@"(ignored AVDTP packet type %d message %d)", ptype, mtype); return; }
    NSMutableData *r = [NSMutableData new]; uint8_t h[2] = {(uint8_t)(label << 4 | 2), (uint8_t)id}; [r appendBytes:h length:2];
    static const uint8_t caps[] = {0x01, 0x00, 0x07, 0x06, 0x00, 0x00, 0xff, 0xff, 0x02, 0x35};   // media transport; SBC: every rate/mode/block/subband/allocation, bitpool 2-53
    switch (id) {
    case 1: { uint8_t sep[2] = {1 << 2, 0 << 4 | 1 << 3}; [r appendBytes:sep length:2]; break; }    // one sink endpoint: SEID 1, audio, sink
    case 2: case 12: [r appendBytes:caps length:sizeof caps]; break;
    case 3: self.config = [NSData dataWithBytes:p + 4 length:n > 4 ? n - 4 : 0]; [self describe:p + 4 length:n - 4]; break;
    case 4: [r appendData:self.config ?: [NSData data]]; break;
    case 5: if (n > 3) [self describe:p + 3 length:n - 3]; break;
    case 6: case 7: case 8: case 9: case 10: case 13: break;
    case 11: if (n > 3) [r appendBytes:p + 3 length:n - 3]; break;
    default: h[0] = label << 4 | 1; [r setData:[NSData dataWithBytes:h length:2]];   // general reject
    }
    say(@"Kobo asks %s -> %s", id < 14 ? SIG[id] : "?", (h[0] & 3) == 2 ? "yes" : "rejected");
    if (id == 7) { pkts = bytes = frames = sfsum = sfn = lost = 0; lastseq = -1; }
    [ch writeAsync:(void *)r.bytes length:(UInt16)r.length refcon:nil];
}
- (void)describe:(const uint8_t *)c length:(size_t)n {   // service capabilities: find the codec one
    for (size_t i = 0; i + 2 <= n; i += 2 + c[i + 1]) if (c[i] == 7 && c[i + 1] >= 6 && c[i + 3] == 0) {
        const uint8_t *s = c + i + 4; const char *rt[] = {"48", "44.1", "32", "16"}, *md[] = {"joint stereo", "stereo", "dual", "mono"}; int r = -1, m = -1;
        for (int k = 0; k < 4; k++) { if (s[0] & (0x10 << k)) r = k; if (s[0] & (1 << k)) m = k; }
        say(@"Kobo chose SBC %s kHz, %s, bitpool %d-%d", r >= 0 ? rt[r] : "?", m >= 0 ? md[m] : "?", s[2], s[3]); }
}
- (void)audio:(uint8_t *)p length:(size_t)n {
    if (n < 13 || (p[0] & 0xc0) != 0x80) return; size_t o = 12 + 4 * (p[0] & 15); if (o >= n) return;
    int seq = p[2] << 8 | p[3]; if (lastseq >= 0 && ((lastseq + 1) & 0xffff) != seq) lost++; lastseq = seq;
    int nf = p[o] & 15; o++; pkts++; bytes += n;
    for (int f = 0; f < nf && o + 4 <= n; f++) {
        const uint8_t *s = p + o; if (s[0] != 0x9c) break;
        int fr = s[1] >> 6, bl = 4 * (((s[1] >> 4) & 3) + 1), md = (s[1] >> 2) & 3, al = (s[1] >> 1) & 1, sb = s[1] & 1 ? 8 : 4, bp = s[2], ch = md == 0 ? 1 : 2;
        int len = 4 + (4 * sb * ch) / 8 + (md < 2 ? (bl * ch * bp + 7) / 8 : md == 2 ? (bl * bp + 7) / 8 : (sb + bl * bp + 7) / 8);
        rate = (int[]){16000, 32000, 44100, 48000}[fr]; mode = md; bitpool = bp; blocks = bl; subbands = sb; alloc = al;
        size_t sf = 4 + (md == 3 ? 1 : 0); int bit = md == 3 ? (sb == 8 ? 0 : 4) : 0;     // joint stereo: a byte (8 subbands) or half (4) of join flags first
        if (md == 3 && sb == 4) { sf = 4; bit = 4; }
        for (int k = 0; k < sb * ch; k++) { size_t at = sf + (bit + 4 * k) / 8; if (o + at >= n) break; int v = (s[at] >> (((bit + 4 * k) % 8) ? 0 : 4)) & 15; sfsum += v; sfn++; }
        if (sbcout) fwrite(s, 1, (size_t)len <= n - o ? len : n - o, sbcout);
        frames++; o += len;
    }
}
- (void)tick {
    if (!self.media) return;
    static long lp, lb, lf; long dp = pkts - lp, db = bytes - lb, df = frames - lf; lp = pkts; lb = bytes; lf = frames;
    double loud = sfn ? (double)sfsum / sfn : 0; sfsum = sfn = 0;
    const char *md[] = {"mono", "dual", "stereo", "joint"};
    if (dp || db) say(@"audio: %ld packets, %ld KB/s, %ld frames (%d Hz %s, bitpool %d) loudness %.1f/15 %@%@", dp, db / 1024, df, rate, md[mode & 3], bitpool, loud,
                     loud > 1.5 ? @"SOUND" : @"silence", lost ? [NSString stringWithFormat:@", %ld packets lost so far", lost] : @"");
}
@end

@interface Finder : NSObject <IOBluetoothDeviceInquiryDelegate>
@property (copy) NSString *want; @property BOOL found, done;
@end
@implementation Finder   // looks only for the Kobo's own address; other devices are not printed
- (void)deviceInquiryDeviceFound:(IOBluetoothDeviceInquiry *)s device:(IOBluetoothDevice *)d { NSString *a = [[d.addressString uppercaseString] stringByReplacingOccurrencesOfString:@":" withString:@"-"]; if ([a isEqual:self.want]) { self.found = YES; say(@"scan: found the Kobo (%@)", d.name); [s stop]; } }
- (void)deviceInquiryComplete:(IOBluetoothDeviceInquiry *)s error:(IOReturn)e aborted:(BOOL)ab { self.done = YES; }
@end

@interface Pairer : NSObject
@property BOOL done; @property IOReturn result;
@end
@implementation Pairer   // the Mac starts the pairing with the Kobo and confirms the code itself (the Kobo shows the same code to confirm there)
- (void)devicePairingStarted:(id)p { say(@"pairing: started"); }
- (void)devicePairingConnecting:(id)p { say(@"pairing: connecting"); }
- (void)devicePairingUserConfirmationRequest:(IOBluetoothDevicePair *)p numericValue:(BluetoothNumericValue)v { say(@"pairing: code %06u, confirmed on the Mac's side", (unsigned)v); [p replyUserConfirmation:YES]; }
- (void)devicePairingUserPasskeyNotification:(id)p passkey:(BluetoothPasskey)k { say(@"pairing: passkey %06u", (unsigned)k); }
- (void)devicePairingPINCodeRequest:(IOBluetoothDevicePair *)p { say(@"pairing: the Kobo asks for a PIN: trying 0000"); BluetoothPINCode c = {{'0','0','0','0'}}; [p replyPINCode:4 PINCode:&c]; }
- (void)devicePairingFinished:(id)p error:(IOReturn)e { self.result = e; self.done = YES; say(@"pairing: finished, %@", e ? [NSString stringWithFormat:@"error 0x%x", e] : @"OK"); }
@end

static volatile sig_atomic_t stop;
static void onint(int s) { (void)s; stop = 1; }

int main(int argc, char **argv) { @autoreleasepool {
    if (argc > 1) sbcout = fopen(argv[1], "wb");
    NSDictionary *rec = @{
        @"0001 - ServiceClassIDList": @[uuid(0x110B)],                                                        // Audio Sink
        @"0004 - ProtocolDescriptorList": @[@[uuid(0x0100), u16(25)], @[uuid(0x0019), u16(0x0103)]],          // L2CAP PSM 25, AVDTP 1.3
        @"0005 - BrowseGroupList": @[uuid(0x1002)],
        @"0009 - BluetoothProfileDescriptorList": @[@[uuid(0x110D), u16(0x0103)]],                            // A2DP 1.3
        @"0100 - ServiceName": @"Kobo test headphones",
        @"0311 - SupportedFeatures": u16(0x0001),                                                             // headphone
    };
    // macOS asks the user once whether this app may use Bluetooth; wait for that answer
    CBCentralManager *cb = [[CBCentralManager alloc] initWithDelegate:nil queue:nil]; (void)cb;
    for (int i = 0; CBManager.authorization != CBManagerAuthorizationAllowedAlways; i++) {
        if (CBManager.authorization == CBManagerAuthorizationDenied || CBManager.authorization == CBManagerAuthorizationRestricted) { say(@"Bluetooth is not allowed for this app (System Settings > Privacy & Security > Bluetooth)"); return 1; }
        if (i == 0) say(@"Waiting for permission to use Bluetooth: click Allow in the macOS window");
        [[NSRunLoop currentRunLoop] runMode:NSDefaultRunLoopMode beforeDate:[NSDate dateWithTimeIntervalSinceNow:0.5]]; }
    say(@"Bluetooth allowed");
    if (argc > 2 && !strcmp(argv[1], "--pair")) {
        { Finder *f = [Finder new]; f.want = [[NSString stringWithUTF8String:argv[2]] uppercaseString]; IOBluetoothDeviceInquiry *q = [IOBluetoothDeviceInquiry inquiryWithDelegate:f]; q.inquiryLength = 12; q.updateNewDeviceNames = NO; [q start];
          for (int i = 0; i < 30 && !f.done && !f.found; i++) [[NSRunLoop currentRunLoop] runMode:NSDefaultRunLoopMode beforeDate:[NSDate dateWithTimeIntervalSinceNow:0.5]];
          if (!f.found) say(@"scan: the Kobo was not seen"); [q stop]; }
        IOBluetoothDevice *d = [IOBluetoothDevice deviceWithAddressString:[NSString stringWithUTF8String:argv[2]]]; Pairer *pp = [Pairer new];
        IOBluetoothDevicePair *pr = [IOBluetoothDevicePair pairWithDevice:d]; pr.delegate = pp; IOReturn e = [pr start]; if (e) { say(@"pairing: could not start (0x%x)", e); return 1; }
        for (int i = 0; i < 120 && !pp.done; i++) [[NSRunLoop currentRunLoop] runMode:NSDefaultRunLoopMode beforeDate:[NSDate dateWithTimeIntervalSinceNow:0.5]];
        say(@"Mac side: paired=%d connected=%d", d.isPaired, d.isConnected); return pp.result ? 1 : 0; }
    if (argc > 1 && !strcmp(argv[1], "--probe")) {   // which parts of the service macOS accepts
        NSDictionary *base = @{@"0001 - ServiceClassIDList": @[uuid(0x110B)], @"0100 - ServiceName": @"probe"};
        NSArray *tries = @[@[@"0004 L2CAP 25 + AVDTP", @"0004 - ProtocolDescriptorList", @[@[uuid(0x0100), u16(25)], @[uuid(0x0019), u16(0x0103)]]],
                           @[@"0004 L2CAP 25 only", @"0004 - ProtocolDescriptorList", @[@[uuid(0x0100), u16(25)]]],
                           @[@"0004 L2CAP 0x1001 + AVDTP", @"0004 - ProtocolDescriptorList", @[@[uuid(0x0100), u16(0x1001)], @[uuid(0x0019), u16(0x0103)]]],
                           @[@"0004 L2CAP only, no PSM", @"0004 - ProtocolDescriptorList", @[@[uuid(0x0100)]]],
                           @[@"0005 browse group", @"0005 - BrowseGroupList", @[uuid(0x1002)]],
                           @[@"0009 profile A2DP", @"0009 - BluetoothProfileDescriptorList", @[@[uuid(0x110D), u16(0x0103)]]],
                           @[@"0311 features", @"0311 - SupportedFeatures", u16(1)]];
        for (NSArray *t in tries) { NSMutableDictionary *d = [base mutableCopy]; d[t[1]] = t[2]; IOBluetoothSDPServiceRecord *x = [IOBluetoothSDPServiceRecord publishedServiceRecordWithDictionary:d];
            say(@"%@: %@", t[0], x ? @"accepted" : @"REFUSED"); [x removeServiceRecord]; }
        return 0; }
    IOBluetoothSDPServiceRecord *r = nil;     // just after the permission, Bluetooth may need a moment
    for (int i = 0; i < 10 && !(r = [IOBluetoothSDPServiceRecord publishedServiceRecordWithDictionary:rec]); i++) [[NSRunLoop currentRunLoop] runMode:NSDefaultRunLoopMode beforeDate:[NSDate dateWithTimeIntervalSinceNow:1]];
    if (!r) { say(@"Could not publish the Audio Sink service (is Bluetooth on, and allowed for this app?)"); return 1; }
    say(@"Audio Sink service published. Waiting for the Kobo...");
    Sink *s = [Sink new];
    IOBluetoothUserNotification *n = [IOBluetoothL2CAPChannel registerForChannelOpenNotifications:s selector:@selector(opened:channel:) withPSM:25 direction:kIOBluetoothUserNotificationChannelDirectionIncoming];
    if (!n) say(@"Could not listen on the audio channel number (PSM 25): macOS may keep it for itself");
    signal(SIGINT, onint); signal(SIGTERM, onint);
    while (!stop) { @autoreleasepool { [[NSRunLoop currentRunLoop] runMode:NSDefaultRunLoopMode beforeDate:[NSDate dateWithTimeIntervalSinceNow:1.0]]; [s tick]; } }
    [n unregister]; [r removeServiceRecord]; if (sbcout) fclose(sbcout); say(@"Stopped; the service is gone.");
} return 0; }
