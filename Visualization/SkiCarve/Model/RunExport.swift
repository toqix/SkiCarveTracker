import Foundation

/// Samples per turn (TURN_SAMPLES in turn_processing.h).
nonisolated let turnSamples = 16

nonisolated enum Side: String, Codable, Sendable, CaseIterable {
    case left = "L"
    case right = "R"

    var sign: Double { self == .left ? -1 : 1 }
    var name: String { self == .left ? "Left" : "Right" }
}

/// One turn as stored on the device.
nonisolated struct Turn: Codable, Hashable, Sendable {
    var number: Int
    var side: Side
    var duration: Double  // [s]
    var slope: Double     // [deg]
    var apex: Int         // sample index of the fall line
    var edge: [Double]    // [deg], `turnSamples` values
    var g: [Double]
    var heading: [Double]?  // [deg] from the fall line, raw sign; nil in old exports
}

/// One run as exported by the device (`print_run()` in run_export.c).
nonisolated struct RunExport: Sendable {
    var verticalM: Double = 0
    var durationS: Double = 0
    var runNumber: Int?  // assigned by the tracker when the run is saved
    var name: String?
    var turns: [Turn] = []
}

// MARK: - Parsing

nonisolated enum ExportParser {
    /// Strips the logger prefix `[000000012345] <INF> "task": `.
    static func stripPrefix(_ line: some StringProtocol) -> String {
        let line = line.trimmingCharacters(in: .whitespacesAndNewlines)
        if line.hasPrefix("["), let r = line.range(of: "\": ") {
            return String(line[r.upperBound...])
        }
        return line
    }

    /// Parses a raw UART log (any number of `CSV_BEGIN` .. `CSV_END` blocks) or a saved run file
    /// (one block without markers).
    static func parse(_ text: String) -> [RunExport] {
        let lines = text.split(omittingEmptySubsequences: false, whereSeparator: \.isNewline).map(stripPrefix)
        guard lines.contains("CSV_BEGIN") else {
            return parseBlock(lines).map { [$0] } ?? []
        }
        var runs: [RunExport] = []
        var block: [String]?
        for line in lines {
            if line == "CSV_BEGIN" {
                block = []
            } else if line == "CSV_END" {
                if let b = block, let run = parseBlock(b) { runs.append(run) }
                block = nil
            } else {
                block?.append(line)
            }
        }
        return runs
    }

    /// Parses one block: `# key=value` lines, a CSV header and one row per turn.
    static func parseBlock(_ lines: [String]) -> RunExport? {
        var run = RunExport()
        var header: [String: Int]?

        for raw in lines {
            let line = raw.trimmingCharacters(in: .whitespaces)
            if line.isEmpty { continue }
            if line.hasPrefix("#") {
                let meta = line.dropFirst()
                guard let eq = meta.firstIndex(of: "=") else { continue }
                let key = meta[..<eq].trimmingCharacters(in: .whitespaces)
                let value = meta[meta.index(after: eq)...].trimmingCharacters(in: .whitespaces)
                switch key {
                case "vertical_m": run.verticalM = Double(value) ?? 0
                case "duration_s": run.durationS = Double(value) ?? 0
                case "run_number", "device_run": run.runNumber = Int(value)  // device_run: older files
                case "name" where !value.isEmpty: run.name = value
                default: break
                }
            } else if header == nil {
                let names = line.split(separator: ",").map { $0.trimmingCharacters(in: .whitespaces) }
                header = Dictionary(names.enumerated().map { ($1, $0) }, uniquingKeysWith: { a, _ in a })
            } else if let header, let turn = parseTurn(header: header, line: line) {
                run.turns.append(turn)
            }
        }
        return header == nil ? nil : run
    }

    private static func parseTurn(header: [String: Int], line: String) -> Turn? {
        let cells = line.split(separator: ",", omittingEmptySubsequences: false)
            .map { $0.trimmingCharacters(in: .whitespaces) }
        func get(_ name: String) -> String? {
            guard let i = header[name], i < cells.count else { return nil }
            return cells[i]
        }
        func num(_ name: String) -> Double? { get(name).flatMap(Double.init) }
        func series(_ prefix: String) -> [Double]? {
            var out: [Double] = []
            for k in 0..<turnSamples {
                guard let v = num("\(prefix)_\(k)") else { return nil }
                out.append(v)
            }
            return out
        }

        guard let number = num("number"), let side = get("side"), let duration = num("duration_s"),
              let slope = num("slope_deg"), let apex = num("apex_pos"),
              let edge = series("edge"), let g = series("g")
        else { return nil }
        return Turn(
            number: Int(number),
            side: side == "L" ? .left : .right,
            duration: max(duration, 0.01),
            slope: slope,
            apex: min(max(Int(apex), 0), turnSamples - 1),
            edge: edge,
            g: g,
            heading: series("heading")
        )
    }
}

// MARK: - Identity

extension RunExport {
    /// Identifies the same run of the tracker: run number plus data. Comparing the data too keeps a
    /// new run apart from an old one if the tracker's storage was reset and numbers restart.
    nonisolated var fingerprint: String {
        var s = "\(runNumber.map(String.init) ?? "-")|\(String(format: "%.1f|%.1f", verticalM, durationS))"
        for t in turns {
            s += "\n\(t.number),\(t.side.rawValue),\(String(format: "%.2f,%.1f", t.duration, t.slope)),\(t.apex)"
            for v in t.edge { s += String(format: ",%.1f", v) }
            for v in t.g { s += String(format: ",%.2f", v) }
            for v in t.heading ?? [] { s += String(format: ",%.1f", v) }
        }
        return s
    }
}
