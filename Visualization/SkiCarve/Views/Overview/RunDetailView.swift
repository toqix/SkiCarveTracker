import SwiftData
import SwiftUI

/// One run: the overview dashboard or the turn-by-turn replay.
struct RunDetailView: View {
    enum Tab: Hashable { case overview, turns }

    let run: Run
    @Binding var renaming: Run?
    @State private var analysis: Analysis
    @State private var tab: Tab
    @State private var selectedTurn = 0

    init(run: Run, renaming: Binding<Run?>) {
        self.run = run
        self._renaming = renaming
        #if DEBUG
        self.tab = DebugSnapshot.initialTab == "turns" ? .turns : .overview
        #else
        self.tab = .overview
        #endif
        self.analysis = Analysis(turns: run.decodeTurns())
    }

    var body: some View {
        Group {
            if analysis.turns.isEmpty {
                ContentUnavailableView("No Turns", systemImage: "figure.skiing.downhill",
                                       description: Text("This run contains no turns."))
            } else {
                switch tab {
                case .overview:
                    RunOverview(run: run, analysis: analysis, selectedTurn: $selectedTurn) { turn in
                        selectedTurn = turn
                        withAnimation(.snappy) { tab = .turns }
                    }
                case .turns:
                    TurnReplayView(analysis: analysis, selectedTurn: $selectedTurn)
                }
            }
        }
        .background(Color(nsColor: .underPageBackgroundColor))
        .navigationTitle(run.title)
        .navigationSubtitle(subtitle)
        .toolbar {
            ToolbarItem(placement: .principal) {
                Picker("View", selection: $tab) {
                    Text("Overview").tag(Tab.overview)
                    Text("Turns").tag(Tab.turns)
                }
                .pickerStyle(.segmented)
                .frame(width: 220)
            }
            ToolbarItem(placement: .primaryAction) {
                Button("Rename", systemImage: "pencil") { renaming = run }
                    .help("Rename this run")
            }
        }
        .onAppear { run.isUnread = false }
    }

    private var subtitle: String {
        var s = run.importedAt.formatted(.dateTime.weekday(.wide).day().month(.wide).year().hour().minute())
        if let n = run.runNumber { s += " · Tracker Run #\(n)" }
        return s
    }
}
