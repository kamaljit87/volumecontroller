import Foundation
import CoreBluetooth

let hidUUID = CBUUID(string: "1812")
let timeService = CBUUID(string: "5E1C0001-7A4F-4B2E-9C11-8F6D2A1B0001")
let timeChar = CBUUID(string: "5E1C0002-7A4F-4B2E-9C11-8F6D2A1B0001")

func timeLine() -> String {
    if CommandLine.argc > 1 {
        return CommandLine.arguments[1]
    }
    let fmt = DateFormatter()
    fmt.locale = Locale(identifier: "en_US_POSIX")
    fmt.dateFormat = "'L'yyyy-MM-dd HH:mm:ss"
    return fmt.string(from: Date())
}

final class BleTimeSync: NSObject, CBCentralManagerDelegate, CBPeripheralDelegate {
    private var central: CBCentralManager!
    private let payload: Data
    private var target: CBPeripheral?
    private var finished = false
    var ok = false

    init(line: String) {
        payload = (line + "\n").data(using: .utf8) ?? Data()
        super.init()
        central = CBCentralManager(delegate: self, queue: nil)
    }

    func centralManagerDidUpdateState(_ central: CBCentralManager) {
        guard central.state == .poweredOn else {
            if central.state != .unknown && central.state != .resetting {
                finish(false)
            }
            return
        }
        let connected = central.retrieveConnectedPeripherals(withServices: [hidUUID, timeService])
        let match = connected.first { ($0.name ?? "").localizedCaseInsensitiveContains("MaTouch") }
            ?? connected.first { ($0.name ?? "").localizedCaseInsensitiveContains("Volume") }
        guard let peripheral = match else {
            finish(false)
            return
        }
        target = peripheral
        peripheral.delegate = self
        if peripheral.state == .connected {
            peripheral.discoverServices([timeService])
        } else {
            central.connect(peripheral)
        }
    }

    func centralManager(_ central: CBCentralManager, didConnect peripheral: CBPeripheral) {
        peripheral.delegate = self
        peripheral.discoverServices([timeService])
    }

    func centralManager(_ central: CBCentralManager, didFailToConnect peripheral: CBPeripheral, error: Error?) {
        finish(false)
    }

    func peripheral(_ peripheral: CBPeripheral, didDiscoverServices error: Error?) {
        guard let service = peripheral.services?.first(where: { $0.uuid == timeService }) else {
            finish(false)
            return
        }
        peripheral.discoverCharacteristics([timeChar], for: service)
    }

    func peripheral(_ peripheral: CBPeripheral, didDiscoverCharacteristicsFor service: CBService, error: Error?) {
        guard let characteristic = service.characteristics?.first(where: { $0.uuid == timeChar }) else {
            finish(false)
            return
        }
        peripheral.writeValue(payload, for: characteristic, type: .withoutResponse)
        DispatchQueue.main.asyncAfter(deadline: .now() + 0.25) {
            self.finish(true)
        }
    }

    private func finish(_ success: Bool) {
        guard !finished else { return }
        finished = true
        ok = success
        CFRunLoopStop(CFRunLoopGetMain())
    }
}

let sync = BleTimeSync(line: timeLine())
DispatchQueue.main.asyncAfter(deadline: .now() + 6) {
    CFRunLoopStop(CFRunLoopGetMain())
}
CFRunLoopRun()
exit(sync.ok ? 0 : 1)
