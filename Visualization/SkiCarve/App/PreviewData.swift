#if DEBUG
import Foundation
import SwiftData
import SwiftUI

/// Synthetic runs for SwiftUI previews.
enum PreviewData {
    static func export(turns count: Int = 14, number: Int = 7) -> RunExport {
        let turns = (0..<count).map { i -> Turn in
            let side: Side = i.isMultiple(of: 2) ? .left : .right
            let depth = 35 + Double((i * 7) % 25) + (side == .right ? 6 : 0)
            let edge = (0..<turnSamples).map { k -> Double in
                let p = Double(k) / Double(turnSamples - 1)
                return depth * sin(.pi * pow(p, 0.8)) + 4
            }
            let g = edge.map { 1 / cos($0 * .pi / 180) * (0.85 + 0.1 * Double(i % 3)) }
            let heading = (0..<turnSamples).map { k -> Double in
                side.sign * (-50 + 100 * Double(k) / Double(turnSamples - 1))
            }
            return Turn(number: i, side: side, duration: 1.6 + 0.3 * Double(i % 4), slope: 22, apex: 7,
                        edge: edge, g: g, heading: heading)
        }
        return RunExport(verticalM: 180, durationS: 0, runNumber: number, name: "Corviglia, first run", turns: turns)
    }

    static let container: ModelContainer = {
        let container = try! ModelContainer(for: Run.self, configurations: ModelConfiguration(isStoredInMemoryOnly: true))
        let ctx = container.mainContext
        ctx.insert(Run(export: export(), importedAt: .now))
        ctx.insert(Run(export: export(turns: 8, number: 6), importedAt: .now.addingTimeInterval(-3600)))
        ctx.insert(Run(export: export(turns: 20, number: 5), importedAt: .now.addingTimeInterval(-90_000)))
        return container
    }()

    static var run: Run { try! container.mainContext.fetch(FetchDescriptor<Run>(sortBy: [SortDescriptor(\.importedAt, order: .reverse)])).first! }
}

#Preview("App", traits: .fixedLayout(width: 1440, height: 900)) {
    ContentView()
        .environment(TrackerConnection())
        .modelContainer(PreviewData.container)
}

#Preview("Overview", traits: .fixedLayout(width: 1150, height: 1100)) {
    RunOverview(run: PreviewData.run, analysis: Analysis(turns: PreviewData.run.decodeTurns()),
                selectedTurn: .constant(3), openTurn: { _ in })
        .background(Color(nsColor: .underPageBackgroundColor))
}

#Preview("Turns", traits: .fixedLayout(width: 1150, height: 800)) {
    TurnReplayView(analysis: Analysis(turns: PreviewData.run.decodeTurns()), selectedTurn: .constant(3))
        .background(Color(nsColor: .underPageBackgroundColor))
}
#endif
