#if DEBUG
import AppKit

/// Debug aid for inspecting the UI without screen recording: with the environment variable
/// SKICARVE_SNAPSHOT=1 the window is written to Application Support/snapshot.png (inside the app's
/// container) every two seconds. SKICARVE_TAB=turns opens runs on the Turns tab.
enum DebugSnapshot {
    static var isEnabled: Bool { ProcessInfo.processInfo.environment["SKICARVE_SNAPSHOT"] == "1" }
    static var initialTab: String? { ProcessInfo.processInfo.environment["SKICARVE_TAB"] }

    static func run() async {
        guard isEnabled else { return }
        let url = URL.applicationSupportDirectory.appending(path: "snapshot.png")
        while !Task.isCancelled {
            try? await Task.sleep(for: .seconds(2))
            guard let window = NSApp.windows.first(where: { $0.isVisible && $0.contentView != nil }),
                  let view = window.contentView?.superview ?? window.contentView,
                  let rep = view.bitmapImageRepForCachingDisplay(in: view.bounds)
            else { continue }
            view.cacheDisplay(in: view.bounds, to: rep)
            try? rep.representation(using: .png, properties: [:])?.write(to: url)
        }
    }
}
#endif
