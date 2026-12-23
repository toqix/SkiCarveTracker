import SwiftData
import SwiftUI

/// Runs grouped by day, newest first.
struct RunList: View {
    var runs: [Run]
    @Binding var selection: Run?
    @Binding var renaming: Run?
    @Binding var deleting: Run?

    var body: some View {
        List(selection: $selection) {
            ForEach(days, id: \.day) { group in
                Section(group.title) {
                    ForEach(group.runs) { run in
                        RunRow(run: run)
                            .tag(run)
                            .contextMenu {
                                Button("Rename…", systemImage: "pencil") { renaming = run }
                                Divider()
                                Button("Delete…", systemImage: "trash", role: .destructive) { deleting = run }
                            }
                    }
                }
            }
        }
        .listStyle(.sidebar)
        .navigationTitle("Runs")
        .overlay {
            if runs.isEmpty {
                ContentUnavailableView("No Runs", systemImage: "snowflake",
                                       description: Text("Connect the tracker or drop an export file."))
            }
        }
    }

    private var days: [(day: Date, title: String, runs: [Run])] {
        let calendar = Calendar.current
        let groups = Dictionary(grouping: runs) { calendar.startOfDay(for: $0.importedAt) }
        return groups.keys.sorted(by: >).map { day in
            (day, Self.title(for: day, calendar: calendar), groups[day] ?? [])
        }
    }

    private static func title(for day: Date, calendar: Calendar) -> String {
        if calendar.isDateInToday(day) { return "Today" }
        if calendar.isDateInYesterday(day) { return "Yesterday" }
        if calendar.isDate(day, equalTo: .now, toGranularity: .year) {
            return day.formatted(.dateTime.weekday(.wide).day().month(.wide))
        }
        return day.formatted(.dateTime.day().month(.wide).year())
    }
}

private struct RunRow: View {
    var run: Run

    var body: some View {
        HStack(spacing: 10) {
            Image(systemName: "figure.skiing.downhill")
                .font(.system(size: 14, weight: .semibold))
                .foregroundStyle(.white)
                .frame(width: 30, height: 30)
                .background(Theme.edgeColor(run.bestEdge).gradient, in: .circle)
            VStack(alignment: .leading, spacing: 2) {
                HStack {
                    Text(run.title)
                        .font(.body.weight(.medium))
                        .lineLimit(1)
                    Spacer()
                    Text(run.importedAt, format: .dateTime.hour().minute())
                        .font(.caption)
                        .foregroundStyle(.secondary)
                }
                HStack {
                    Text("\(run.turnCount) turns · \(run.bestEdge.degrees) · \(String(format: "%.1f", run.peakG)) g")
                        .font(.caption)
                        .foregroundStyle(.secondary)
                    Spacer()
                    if run.isUnread {
                        Circle().fill(.tint).frame(width: 7, height: 7)
                    }
                }
            }
        }
        .padding(.vertical, 3)
    }
}
