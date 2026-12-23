import SwiftData
import SwiftUI

@main
struct SkiCarveApp: App {
    @State private var tracker = TrackerConnection()

    var body: some Scene {
        WindowGroup("Ski Carve Tracker") {
            ContentView()
                .environment(tracker)
                .frame(minWidth: 1000, minHeight: 640)
                #if DEBUG
                .task { await DebugSnapshot.run() }
                #endif
        }
        .modelContainer(for: Run.self)
        .defaultSize(width: 1440, height: 900)
    }
}
