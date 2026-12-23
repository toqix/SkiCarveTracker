import Foundation
import IOKit
import IOKit.serial

/// A serial device found in the I/O Registry.
nonisolated struct SerialPort: Hashable, Identifiable, Sendable {
    var path: String       // /dev/cu.*
    var isTracker: Bool    // likely the board (ST-LINK virtual COM port)
    var id: String { path }
    var name: String { path.replacingOccurrences(of: "/dev/", with: "") }

    /// Serial ports, likely boards first.
    static func available() -> [SerialPort] {
        guard let matching = IOServiceMatching(kIOSerialBSDServiceValue) else { return [] }
        var iterator: io_iterator_t = 0
        guard IOServiceGetMatchingServices(kIOMainPortDefault, matching, &iterator) == KERN_SUCCESS else { return [] }
        defer { IOObjectRelease(iterator) }

        var ports: [SerialPort] = []
        while case let service = IOIteratorNext(iterator), service != 0 {
            defer { IOObjectRelease(service) }
            guard let path = IORegistryEntryCreateCFProperty(service, kIOCalloutDeviceKey as CFString, kCFAllocatorDefault, 0)?
                .takeRetainedValue() as? String
            else { continue }
            let lower = path.lowercased()
            if ["bluetooth", "debug-console", "wlan"].contains(where: lower.contains) { continue }

            let options = IOOptionBits(kIORegistryIterateRecursively | kIORegistryIterateParents)
            let vendor = IORegistryEntrySearchCFProperty(service, kIOServicePlane, "idVendor" as CFString, kCFAllocatorDefault, options) as? Int
            let product = IORegistryEntrySearchCFProperty(service, kIOServicePlane, "USB Product Name" as CFString, kCFAllocatorDefault, options) as? String
            let tracker = vendor == 0x0483 || (product?.contains("STLink") ?? false)
                || lower.contains("usbmodem") || lower.contains("stlink")
            ports.append(SerialPort(path: path, isTracker: tracker))
        }
        return ports.sorted { ($0.isTracker ? 0 : 1, $0.path) < ($1.isTracker ? 0 : 1, $1.path) }
    }
}

/// Reads the device log on a background thread and reports every exported block
/// (`CSV_BEGIN` .. `CSV_END`).
nonisolated final class SerialReader: @unchecked Sendable {
    enum Event: Sendable {
        case receiving
        case block(String)
        case failed(String)
    }

    static let baud = speed_t(B115200)  // huart2 in Core/Src/usart.c

    private let path: String
    private let handler: @Sendable (Event) -> Void
    private let lock = NSLock()
    private var stopped = false

    init(path: String, handler: @escaping @Sendable (Event) -> Void) {
        self.path = path
        self.handler = handler
    }

    func start() {
        let thread = Thread { [self] in run() }
        thread.name = "SerialReader"
        thread.start()
    }

    func stop() {
        lock.withLock { stopped = true }
    }

    private var isStopped: Bool { lock.withLock { stopped } }

    private func run() {
        let fd = open(path, O_RDWR | O_NOCTTY | O_NONBLOCK)
        guard fd >= 0 else {
            return handler(.failed("Cannot open \(path): \(String(cString: strerror(errno)))"))
        }
        defer { close(fd) }

        // Raw 8N1 at 115200, reads time out after 100 ms so `stop()` is noticed.
        var tio = termios()
        tcgetattr(fd, &tio)
        cfmakeraw(&tio)
        cfsetspeed(&tio, Self.baud)
        tio.c_cflag |= tcflag_t(CLOCAL | CREAD)
        withUnsafeMutableBytes(of: &tio.c_cc) { cc in
            cc[Int(VMIN)] = 0
            cc[Int(VTIME)] = 1
        }
        tcsetattr(fd, TCSANOW, &tio)
        _ = fcntl(fd, F_SETFL, fcntl(fd, F_GETFL) & ~O_NONBLOCK)

        var buffer = [UInt8](repeating: 0, count: 1024)
        var line: [UInt8] = []
        var block: [String]?

        while !isStopped {
            let n = read(fd, &buffer, buffer.count)
            if n < 0 {
                if errno == EAGAIN || errno == EINTR { continue }
                return handler(.failed("Connection lost: \(String(cString: strerror(errno)))"))
            }
            for byte in buffer[..<n] {
                guard byte == UInt8(ascii: "\n") else {
                    line.append(byte)
                    continue
                }
                let content = ExportParser.stripPrefix(String(decoding: line, as: UTF8.self))
                line.removeAll(keepingCapacity: true)

                if content == "CSV_BEGIN" {
                    block = [content]
                    handler(.receiving)
                } else if block != nil {
                    block?.append(content)
                    if content == "CSV_END" {
                        handler(.block(block!.joined(separator: "\n")))
                        block = nil
                    }
                }
            }
        }
    }
}
