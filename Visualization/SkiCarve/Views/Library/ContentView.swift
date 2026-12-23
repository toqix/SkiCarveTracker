import SwiftData
import SwiftUI
import UniformTypeIdentifiers

/// App shell: runs and the tracker import in the sidebar, the selected run on the right.
struct ContentView: View {
    @Environment(\.modelContext) private var context
    @Query(sort: \Run.importedAt, order: .reverse) private var runs: [Run]

    @State private var selection: Run?
    @State private var isImporting = false
    @State private var isDropTargeted = false
    @State private var notice: Notice?
    @State private var renaming: Run?
    @State private var deleting: Run?

    var body: some View {
        NavigationSplitView {
            RunList(runs: runs, selection: $selection, renaming: $renaming, deleting: $deleting)
                .safeAreaInset(edge: .bottom) {
                    TrackerCard(onRuns: addRuns)
                        .padding(10)
                }
                .navigationSplitViewColumnWidth(min: 260, ideal: 290, max: 360)
        } detail: {
            if let run = selection {
                RunDetailView(run: run, renaming: $renaming)
                    .id(run.persistentModelID)
            } else {
                EmptyLibraryView(hasRuns: !runs.isEmpty, importFile: { isImporting = true })
            }
        }
        .toolbar {
            ToolbarItem(placement: .navigation) {
                Button("Import File", systemImage: "square.and.arrow.down") { isImporting = true }
                    .keyboardShortcut("o")
                    .help("Import run exports or UART logs (⌘O)")
            }
        }
        .fileImporter(isPresented: $isImporting, allowedContentTypes: [.commaSeparatedText, .plainText, .log, .data],
                      allowsMultipleSelection: true) { result in
            if case .success(let urls) = result { importFiles(urls) }
        }
        .dropDestination(for: URL.self) { urls, _ in
            importFiles(urls)
            return true
        } isTargeted: { isDropTargeted = $0 }
        .overlay {
            if isDropTargeted {
                RoundedRectangle(cornerRadius: 16)
                    .strokeBorder(Color.accentColor, style: StrokeStyle(lineWidth: 3, dash: [10, 6]))
                    .padding(8)
                    .allowsHitTesting(false)
            }
        }
        .overlay(alignment: .bottom) {
            if let notice {
                NoticeBanner(notice: notice)
                    .padding(.bottom, 24)
                    .transition(.move(edge: .bottom).combined(with: .opacity))
            }
        }
        .animation(.spring(duration: 0.35), value: notice)
        .task(id: notice) {
            guard notice != nil, (try? await Task.sleep(for: .seconds(4))) != nil else { return }
            notice = nil
        }
        .modifier(RenameAlert(run: $renaming))
        .confirmationDialog("Delete “\(deleting?.title ?? "")”?", isPresented: .present($deleting), titleVisibility: .visible,
                            presenting: deleting) { run in
            Button("Delete Run", role: .destructive) { delete(run) }
        } message: { _ in
            Text("The run is removed from this Mac. This cannot be undone.")
        }
        .onDeleteCommand { deleting = selection }
        .onAppear { selection = selection ?? runs.first }
    }

    private func addRuns(_ exports: [RunExport]) {
        show(RunImporter.add(exports, to: context))
    }

    private func importFiles(_ urls: [URL]) {
        show(RunImporter.importFiles(urls, to: context))
    }

    private func show(_ result: RunImporter.Result) {
        if let newest = result.added.max(by: { $0.importedAt < $1.importedAt }) {
            selection = newest
        }
        notice = Notice(text: result.message, isSuccess: !result.added.isEmpty)
    }

    private func delete(_ run: Run) {
        if selection == run {
            let i = runs.firstIndex(of: run) ?? 0
            let rest = runs.filter { $0 != run }
            selection = rest.isEmpty ? nil : rest[min(i, rest.count - 1)]
        }
        context.delete(run)
        try? context.save()
    }
}

// MARK: - Supporting views

struct Notice: Equatable {
    var id = UUID()
    var text: String
    var isSuccess: Bool
}

private struct NoticeBanner: View {
    var notice: Notice

    var body: some View {
        Label(notice.text, systemImage: notice.isSuccess ? "checkmark.circle.fill" : "info.circle.fill")
            .font(.callout.weight(.medium))
            .symbolRenderingMode(.multicolor)
            .padding(.horizontal, 16)
            .padding(.vertical, 10)
            .glassEffect(.regular, in: .capsule)
    }
}

private struct EmptyLibraryView: View {
    var hasRuns: Bool
    var importFile: () -> Void

    var body: some View {
        ContentUnavailableView {
            Label(hasRuns ? "No Run Selected" : "No Runs Yet", systemImage: "figure.skiing.downhill")
        } description: {
            VStack(alignment: .leading, spacing: 6) {
                Text("1. Plug the tracker in via USB and press Connect.")
                Text("2. Press the left button on the tracker to export its runs.")
                Text("3. Runs appear in the sidebar and are saved automatically.")
            }
            .padding(.top, 4)
        } actions: {
            Button("Import Export File…", action: importFile)
            Text("You can also drop export files or saved runs here.")
                .font(.caption)
                .foregroundStyle(.secondary)
        }
    }
}

/// Asks for a new run name.
struct RenameAlert: ViewModifier {
    @Binding var run: Run?
    @State private var text = ""

    func body(content: Content) -> some View {
        content
            .alert("Rename Run", isPresented: .present($run)) {
                TextField("Name", text: $text, prompt: Text("e.g. Corviglia, first run"))
                Button("Save") {
                    let name = text.trimmingCharacters(in: .whitespacesAndNewlines)
                    run?.name = name.isEmpty ? nil : name
                }
                .keyboardShortcut(.defaultAction)
                Button("Cancel", role: .cancel) {}
            }
            .onChange(of: run) { text = run?.name ?? "" }
    }
}

extension Binding where Value == Bool {
    /// True while the optional is set; setting false clears it.
    static func present<T>(_ item: Binding<T?>) -> Binding<Bool> {
        Binding(get: { item.wrappedValue != nil }, set: { if !$0 { item.wrappedValue = nil } })
    }
}
