import SwiftUI

/// Connect to the tracker over USB and receive exported runs.
struct TrackerCard: View {
    @Environment(TrackerConnection.self) private var tracker
    var onRuns: ([RunExport]) -> Void

    var body: some View {
        @Bindable var tracker = tracker

        VStack(alignment: .leading, spacing: 10) {
            Label("Tracker", systemImage: "sensor.tag.radiowaves.forward.fill")
                .font(.subheadline.weight(.semibold))
                .foregroundStyle(.tint)

            if let port = tracker.connectedPort {
                HStack(spacing: 8) {
                    Circle()
                        .fill(statusColor)
                        .frame(width: 8, height: 8)
                        .phaseAnimator([1.0, 0.35]) { dot, opacity in
                            dot.opacity(tracker.status == .receiving || tracker.status == .waiting ? opacity : 1)
                        } animation: { _ in .easeInOut(duration: 0.8) }
                    Text(statusText)
                        .font(.callout.weight(.medium))
                        .foregroundStyle(statusColor)
                        .lineLimit(2)
                }
                Text("\(port.name) · \(tracker.received) received")
                    .font(.caption)
                    .foregroundStyle(.secondary)
                if case .failed = tracker.status {
                } else {
                    Text("Press the left button on the tracker to export new runs.")
                        .font(.caption)
                        .foregroundStyle(.secondary)
                        .fixedSize(horizontal: false, vertical: true)
                }
                Button(isFailed ? "Close" : "Disconnect") { tracker.disconnect() }
                    .frame(maxWidth: .infinity)
                    .controlSize(.large)
            } else {
                if tracker.ports.isEmpty {
                    Text("No serial port found. Plug in the tracker via USB.")
                        .font(.caption)
                        .foregroundStyle(.secondary)
                        .fixedSize(horizontal: false, vertical: true)
                } else {
                    Picker("Port", selection: $tracker.selectedPath) {
                        ForEach(tracker.ports) { port in
                            Text(port.name).tag(Optional(port.path))
                        }
                    }
                    .labelsHidden()
                }
                Button {
                    tracker.connect(onRuns: onRuns)
                } label: {
                    Label("Connect", systemImage: "cable.connector")
                        .frame(maxWidth: .infinity)
                }
                .buttonStyle(.glassProminent)
                .controlSize(.large)
                .disabled(tracker.selectedPath == nil)
            }
        }
        .padding(14)
        .frame(maxWidth: .infinity, alignment: .leading)
        .glassEffect(.regular, in: .rect(cornerRadius: 16))
        .task(id: tracker.isConnected) {
            while !Task.isCancelled && !tracker.isConnected {
                tracker.refreshPorts()
                try? await Task.sleep(for: .seconds(2))
            }
        }
    }

    private var isFailed: Bool {
        if case .failed = tracker.status { true } else { false }
    }

    private var statusText: String {
        switch tracker.status {
        case .disconnected: "Disconnected"
        case .waiting: "Waiting for export"
        case .receiving: "Receiving run…"
        case .failed(let message): message
        }
    }

    private var statusColor: Color {
        switch tracker.status {
        case .failed: .red
        case .receiving: .accentColor
        default: .green
        }
    }
}
