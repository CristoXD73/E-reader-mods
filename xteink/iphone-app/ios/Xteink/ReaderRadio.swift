import Foundation
import CoreBluetooth
import CoreLocation

final class ReaderRadio: NSObject, CBCentralManagerDelegate, CLLocationManagerDelegate {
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

    static let doorbellNote = "This iPhone and this Mac cannot send the Bluetooth wake call. Apple only lets apps advertise a name and service IDs, and the Xteink listens for manufacturer data. Wake the reader, or wait until it joins Wi-Fi on its own."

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
            heardAt = Date()
            rssi = RSSI.intValue
            requestPlaceIfNeeded()
        }
    }

    func locationManagerDidChangeAuthorization(_ manager: CLLocationManager) {
        requestPlaceIfNeeded()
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
