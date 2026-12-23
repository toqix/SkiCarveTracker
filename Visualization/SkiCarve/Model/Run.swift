import Foundation
import SwiftData

/// One imported run. Turns are stored as an encoded blob; the summary values the list needs are
/// stored alongside so the sidebar never has to decode them.
@Model
final class Run {
    var importedAt: Date
    var name: String?
    var runNumber: Int?
    var verticalM: Double
    var durationS: Double
    @Attribute(.externalStorage) var turnsData: Data
    var fingerprint: String
    var turnCount: Int
    var bestEdge: Double
    var peakG: Double
    /// Imported but not opened yet.
    var isUnread: Bool

    init(export: RunExport, importedAt: Date) {
        self.importedAt = importedAt
        name = export.name
        runNumber = export.runNumber
        verticalM = export.verticalM
        durationS = export.durationS
        turnsData = (try? JSONEncoder().encode(export.turns)) ?? Data()
        fingerprint = export.fingerprint
        turnCount = export.turns.count
        bestEdge = export.turns.compactMap { $0.edge.max() }.max() ?? 0
        peakG = export.turns.compactMap { $0.g.max() }.max() ?? 0
        isUnread = true
    }

    var title: String {
        if let name, !name.isEmpty { return name }
        return "Run \(importedAt.formatted(date: .omitted, time: .shortened))"
    }

    /// Decodes the turns; call once per opened run (see `Analysis`).
    func decodeTurns() -> [Turn] {
        (try? JSONDecoder().decode([Turn].self, from: turnsData)) ?? []
    }
}
