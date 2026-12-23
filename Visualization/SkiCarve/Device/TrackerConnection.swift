import Foundation
import Observation

/// Import from the tracker over UART: port selection and the state of a running connection.
@Observable
final class TrackerConnection {
    enum Status: Equatable {
        case disconnected
        case waiting
        case receiving
        case failed(String)
    }

    private(set) var ports: [SerialPort] = []
    var selectedPath: String?
    private(set) var status: Status = .disconnected
    private(set) var connectedPort: SerialPort?
    private(set) var received = 0

    private var reader: SerialReader?
    private var onRuns: (([RunExport]) -> Void)?

    var isConnected: Bool { connectedPort != nil }

    func refreshPorts() {
        guard !isConnected else { return }
        ports = SerialPort.available()
        if selectedPath.map({ p in !ports.contains { $0.path == p } }) ?? true {
            selectedPath = ports.first?.path
        }
    }

    /// Opens the selected port; every exported run is passed to `onRuns`.
    func connect(onRuns: @escaping ([RunExport]) -> Void) {
        guard let path = selectedPath, let port = ports.first(where: { $0.path == path }) else { return }
        disconnect()
        connectedPort = port
        received = 0
        status = .waiting
        self.onRuns = onRuns
        let reader = SerialReader(path: path) { [weak self] event in
            Task { @MainActor in self?.handle(event) }
        }
        self.reader = reader
        reader.start()
    }

    func disconnect() {
        reader?.stop()
        reader = nil
        connectedPort = nil
        status = .disconnected
        refreshPorts()
    }

    private func handle(_ event: SerialReader.Event) {
        guard reader != nil else { return }
        switch event {
        case .receiving:
            status = .receiving
        case .block(let text):
            status = .waiting
            let runs = ExportParser.parse(text)
            received += runs.count
            onRuns?(runs)
        case .failed(let message):
            status = .failed(message)
        }
    }
}
