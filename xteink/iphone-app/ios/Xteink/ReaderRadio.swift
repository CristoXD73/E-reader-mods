import Foundation
import CoreBluetooth
import CoreLocation
import CryptoKit

final class ReaderRadio: NSObject, CBCentralManagerDelegate, CBPeripheralManagerDelegate, CLLocationManagerDelegate {
    static let shared = ReaderRadio()

    private var central: CBCentralManager?
    private var locator = CLLocationManager()
    private var want: Data?
    private var address: Data?
    private(set) var heardAt: Date?
    private(set) var rssi: Int?
    private(set) var place: CLLocation?
    private var scanning = false
    var onPlace: ((CLLocation) -> Void)?
    /// The reader's own signal was picked up, with or without Wi-Fi.
    var onHeard: () -> Void = {}

    static let doorbellNote = "This phone calls a sleeping reader over Bluetooth. Close by, it answers within a minute. Its power button is always the quickest."

    func start() {
        locator.delegate = self
    }

    func watch(publicKey: Data) {
        guard publicKey.count == 28 else { return }
        want = Data([0x12, 0x19, 0x00]) + publicKey.subdata(in: 6..<28) + Data([publicKey[0] >> 6, 0x00])
        address = Data([publicKey[0] | 0xC0]) + publicKey.subdata(in: 1..<6)
        start()
        if central == nil { central = CBCentralManager(delegate: self, queue: .main) }
        scanIfReady()
    }

    // MARK: Calling a sleeping reader

    /// `link` brings it onto the Wi-Fi with its screen left alone, `wake` starts all of it.
    enum Call: String { case link = "X4 phone link", wake = "X4 phone wake" }

    private var caller: CBPeripheralManager?
    private var wanted: Set<Call> = []
    private var callKey = Data()
    private var onAir: CBUUID?

    /// The other half is findbeacon in the reader's software. The name changes every five minutes.
    static func name(_ call: Call, key: Data, at: Date = Date()) -> Data {
        var number = UInt32(at.timeIntervalSince1970 / 300).littleEndian
        let what = Data(call.rawValue.utf8) + withUnsafeBytes(of: &number) { Data($0) }
        return Data(Data(HMAC<SHA256>.authenticationCode(for: what, using: SymmetricKey(data: key))).prefix(16))
    }

    func call(_ call: Call, on: Bool, key: Data = Data()) {
        DispatchQueue.main.async {
            if on { self.wanted.insert(call); self.callKey = key } else { self.wanted.remove(call) }
            self.sendCall()
        }
    }

    /// Why no call can go out, in words for the owner.
    var callProblem: String {
        if CBManager.authorization == .denied { return "Allow Bluetooth for Xteink in the iPhone's Settings, so it can call the reader." }
        if caller?.state == .poweredOff { return "Turn on Bluetooth, so this phone can call the reader." }
        return ""
    }

    func peripheralManagerDidUpdateState(_ peripheral: CBPeripheralManager) {
        onAir = nil
        sendCall()
    }

    private func sendCall() {
        guard let call: Call = wanted.contains(.wake) ? .wake : wanted.first, callKey.count == 32 else {
            caller?.stopAdvertising()
            onAir = nil
            return
        }
        guard let caller else {
            caller = CBPeripheralManager(delegate: self, queue: .main)
            return
        }
        let name = CBUUID(data: Self.name(call, key: callKey))
        guard caller.state == .poweredOn, name != onAir else { return }
        caller.stopAdvertising()
        caller.startAdvertising([CBAdvertisementDataServiceUUIDsKey: [name]])
        onAir = name
    }

    var nearby: Bool {
        guard let heardAt else { return false }
        return Date().timeIntervalSince(heardAt) < 180
    }

    func requestPlace() {
        requestPlaceIfNeeded()
    }

    func requestPlaceIfNeeded() {
        let status = locator.authorizationStatus
        if status == .notDetermined {
            locator.requestWhenInUseAuthorization()
        }
        #if os(iOS)
        let allowed = status == .authorizedWhenInUse || status == .authorizedAlways || status == .notDetermined
        #else
        let allowed = status == .authorizedAlways || status == .authorized || status == .notDetermined
        #endif
        if allowed {
            locator.requestLocation()
        }
    }

    func centralManagerDidUpdateState(_ central: CBCentralManager) {
        scanIfReady()
    }

    func centralManager(_ central: CBCentralManager, didDiscover peripheral: CBPeripheral, advertisementData: [String: Any], rssi RSSI: NSNumber) {
        guard let want, let payload = advertisementData[CBAdvertisementDataManufacturerDataKey] as? Data else { return }
        let body = payload.count > 2 ? payload.dropFirst(2) : payload[...]
        if Data(body) == want {
            let news = heardAt.map { Date().timeIntervalSince($0) > 60 } ?? true
            heardAt = Date()
            rssi = RSSI.intValue
            if news { onHeard() }
        }
    }

    /// Also called when the app starts, and then nobody has asked for a place yet.
    func locationManagerDidChangeAuthorization(_ manager: CLLocationManager) {
        if manager.authorizationStatus != .notDetermined { requestPlaceIfNeeded() }
    }

    func locationManager(_ manager: CLLocationManager, didUpdateLocations locations: [CLLocation]) {
        guard let latest = locations.last else { return }
        place = latest
        onPlace?(latest)
    }

    func locationManager(_ manager: CLLocationManager, didFailWithError error: Error) {}

    private func scanIfReady() {
        guard let central, central.state == .poweredOn, want != nil, !scanning else { return }
        scanning = true
        central.scanForPeripherals(withServices: nil, options: [CBCentralManagerScanOptionAllowDuplicatesKey: true])
    }
}
