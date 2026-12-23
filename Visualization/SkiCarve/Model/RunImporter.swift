import Foundation
import SwiftData

/// Saves exported runs, skipping the ones imported before.
enum RunImporter {
    struct Result {
        var added: [Run] = []
        var known = 0

        var message: String {
            let new = added.count
            if new == 0 { return known > 0 ? "No new runs (\(known) already imported)" : "No runs found" }
            var text = new == 1 ? "1 new run imported" : "\(new) new runs imported"
            if known > 0 { text += ", \(known) already imported" }
            return text
        }
    }

    /// The tracker exports all stored runs every time: keep only the ones not imported yet.
    /// Runs without turns carry nothing to analyse.
    static func add(_ exports: [RunExport], to context: ModelContext, importedAt: Date = .now) -> Result {
        let existing = Set((try? context.fetch(FetchDescriptor<Run>()))?.map(\.fingerprint) ?? [])
        var seen = existing
        var result = Result()
        for export in exports where !export.turns.isEmpty {
            let fingerprint = export.fingerprint
            guard seen.insert(fingerprint).inserted else {
                result.known += 1
                continue
            }
            let run = Run(export: export, importedAt: importedAt)
            context.insert(run)
            result.added.append(run)
        }
        try? context.save()
        return result
    }

    /// Imports export files or log captures. Run files saved by the old viewer
    /// (`run_YYYYmmdd_HHMMSS[_k].csv`) keep their original import time.
    static func importFiles(_ urls: [URL], to context: ModelContext) -> Result {
        var total = Result()
        for url in urls {
            let access = url.startAccessingSecurityScopedResource()
            defer { if access { url.stopAccessingSecurityScopedResource() } }
            guard let text = try? String(contentsOf: url, encoding: .utf8) else { continue }
            let r = add(ExportParser.parse(text), to: context, importedAt: importedTime(of: url) ?? .now)
            total.added += r.added
            total.known += r.known
        }
        return total
    }

    private static func importedTime(of url: URL) -> Date? {
        let stem = url.deletingPathExtension().lastPathComponent
        guard stem.hasPrefix("run_") else { return nil }
        let stamp = stem.dropFirst(4).prefix(15)
        let f = DateFormatter()
        f.locale = Locale(identifier: "en_US_POSIX")
        f.dateFormat = "yyyyMMdd_HHmmss"
        return f.date(from: String(stamp))
    }
}
