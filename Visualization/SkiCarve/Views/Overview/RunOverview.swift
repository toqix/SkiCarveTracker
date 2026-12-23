import SwiftUI

/// Run dashboard: highlights, the track, per-turn charts, balance and insights.
struct RunOverview: View {
    let run: Run
    let analysis: Analysis
    @Binding var selectedTurn: Int
    var openTurn: (Int) -> Void

    var body: some View {
        ScrollView {
            VStack(alignment: .leading, spacing: 16) {
                SummaryGrid(run: run, analysis: analysis)

                HStack(alignment: .top, spacing: 16) {
                    TrackCard(analysis: analysis, selectedTurn: $selectedTurn, openTurn: openTurn)
                        .frame(width: 340)
                        .frame(maxHeight: .infinity)

                    VStack(spacing: 16) {
                        PerTurnCard(analysis: analysis, selectedTurn: $selectedTurn, openTurn: openTurn)
                        HStack(alignment: .top, spacing: 16) {
                            ProfileCard(analysis: analysis, selectedTurn: selectedTurn)
                            EdgeLoadCard(analysis: analysis, selectedTurn: $selectedTurn)
                        }
                        .fixedSize(horizontal: false, vertical: true)
                    }
                }
                .fixedSize(horizontal: false, vertical: true)

                HStack(alignment: .top, spacing: 16) {
                    BalanceCard(analysis: analysis)
                        .frame(width: 340)
                        .frame(maxHeight: .infinity, alignment: .top)
                    InsightsCard(analysis: analysis)
                        .frame(maxHeight: .infinity, alignment: .top)
                }
                .fixedSize(horizontal: false, vertical: true)
            }
            .padding(20)
        }
        .background {
            // Keyboard: ← → select a turn, return opens it.
            SwiftUI.Group {
                Button("Previous Turn") { step(-1) }.keyboardShortcut(.leftArrow, modifiers: [])
                Button("Next Turn") { step(1) }.keyboardShortcut(.rightArrow, modifiers: [])
                Button("Open Turn") { openTurn(selectedTurn) }.keyboardShortcut(.return, modifiers: [])
            }
            .opacity(0)
            .accessibilityHidden(true)
        }
    }

    private func step(_ d: Int) {
        let n = analysis.turns.count
        withAnimation(.snappy) { selectedTurn = (selectedTurn + d + n) % n }
    }
}

/// Health-style highlight tiles.
private struct SummaryGrid: View {
    let run: Run
    let analysis: Analysis

    var body: some View {
        let n = analysis.turns.count
        let left = analysis.turns.filter { $0.side == .left }.count
        let duration = run.durationS > 0 ? run.durationS : analysis.track.total

        ViewThatFits(in: .horizontal) {
            HStack(spacing: 12) { tiles(n: n, left: left, duration: duration) }
            LazyVGrid(columns: [GridItem(.adaptive(minimum: 128), spacing: 12)], spacing: 12) {
                tiles(n: n, left: left, duration: duration)
            }
        }
    }

    @ViewBuilder
    private func tiles(n: Int, left: Int, duration: Double) -> some View {
            StatTile(title: "Turns", symbol: "point.topleft.down.to.point.bottomright.curvepath.fill",
                     color: .accentColor, value: "\(n)")
            StatTile(title: "Left / Right", symbol: "arrow.left.arrow.right", color: Theme.left,
                     value: "\(left) / \(n - left)")
            StatTile(title: "Duration", symbol: "stopwatch.fill", color: Theme.time, value: formatDuration(duration))
            StatTile(title: "Vertical", symbol: "mountain.2.fill", color: .brown,
                     value: run.verticalM > 0 ? "\(Int(run.verticalM.rounded()))" : "—", unit: run.verticalM > 0 ? "m" : "")
            StatTile(title: "Avg Max Edge", symbol: "angle", color: Theme.edge, value: analysis.meanEdge.degrees)
            StatTile(title: "Best Edge", symbol: "star.fill", color: Theme.edgeColor(analysis.bestEdge),
                     value: analysis.bestEdge.degrees)
            StatTile(title: "Peak Load", symbol: "gauge.with.dots.needle.67percent", color: Theme.load,
                     value: String(format: "%.2f", analysis.peakG), unit: "g")
    }
}
