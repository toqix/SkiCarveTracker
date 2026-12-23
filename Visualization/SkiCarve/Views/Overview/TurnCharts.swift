import Charts
import SwiftUI

private let sideScale: KeyValuePairs<String, Color> = ["Left": Theme.left, "Right": Theme.right]

// MARK: - Per turn

/// Max edge or peak load of every turn, Health-style bars with a selection callout.
struct PerTurnCard: View {
    enum Measure: String, CaseIterable { case edge = "Max Edge", load = "Peak Load" }

    let analysis: Analysis
    @Binding var selectedTurn: Int
    var openTurn: (Int) -> Void
    @State private var metric: Measure = .edge
    @State private var hovered: Int?

    var body: some View {
        Card("Per Turn", symbol: "chart.bar.fill", color: metric == .edge ? Theme.edge : Theme.load) {
            Button("Open Turn \(analysis.turns[selectedTurn].number)", systemImage: "play.circle.fill") { openTurn(selectedTurn) }
                .buttonStyle(.borderless)
        } content: {
            HStack(alignment: .firstTextBaseline) {
                VStack(alignment: .leading, spacing: 0) {
                    Text("Average").font(.caption).foregroundStyle(.secondary)
                    SwiftUI.Group {
                        switch metric {
                        case .edge: Metric(value: mean.degrees)
                        case .load: Metric(value: String(format: "%.2f", mean), unit: "g")
                        }
                    }
                }
                Spacer()
                Picker("Metric", selection: $metric.animation(.snappy)) {
                    ForEach(Measure.allCases, id: \.self) { Text($0.rawValue) }
                }
                .pickerStyle(.segmented)
                .labelsHidden()
                .frame(width: 200)
            }

            Chart {
                ForEach(analysis.turns.indices, id: \.self) { i in
                    BarMark(x: .value("Turn", i), y: .value(metric.rawValue, value(i)), width: .fixed(barWidth))
                        .foregroundStyle(by: .value("Side", analysis.turns[i].side.name))
                        .opacity(i == selectedTurn || i == hovered ? 1 : 0.45)
                        .cornerRadius(3)
                }
                RuleMark(y: .value("Average", mean))
                    .foregroundStyle(Color.gray)
                    .lineStyle(StrokeStyle(lineWidth: 1, dash: [4, 3]))
                if let hovered {
                    RuleMark(x: .value("Turn", hovered))
                        .foregroundStyle(Color.gray.opacity(0.4))
                        .zIndex(-1)
                        .annotation(position: .top, spacing: 4, overflowResolution: .init(x: .fit(to: .chart), y: .disabled)) {
                            callout(hovered)
                        }
                }
            }
            .chartForegroundStyleScale(sideScale)
            .chartXScale(domain: -0.6...(Double(analysis.turns.count) - 0.4))
            .chartXAxis {
                AxisMarks(values: xTicks) { v in
                    if let i = v.as(Int.self), analysis.turns.indices.contains(i) {
                        AxisValueLabel("\(analysis.turns[i].number)")
                    }
                }
            }
            .chartYAxis {
                AxisMarks(position: .leading) { v in
                    AxisGridLine()
                    AxisValueLabel(metric == .edge ? "\(v.as(Int.self) ?? 0)°" : String(format: "%.1f", v.as(Double.self) ?? 0))
                }
            }
            .chartLegend(position: .bottom, alignment: .leading)
            .chartXSelection(value: $hovered)
            .chartOverlay { proxy in
                GeometryReader { geo in
                    Rectangle().fill(.clear).contentShape(.rect)
                        .gesture(SpatialTapGesture(count: 2).onEnded { e in
                            if let i = index(at: e.location, proxy, geo) { openTurn(i) }
                        }.exclusively(before: SpatialTapGesture().onEnded { e in
                            if let i = index(at: e.location, proxy, geo) { selectedTurn = i }
                        }))
                }
            }
            .frame(height: 200)
            .padding(.top, 8)
        }
    }

    private func value(_ i: Int) -> Double {
        metric == .edge ? analysis.stats[i].edgeMax : analysis.stats[i].gMax
    }

    private var mean: Double {
        let n = Double(max(analysis.stats.count, 1))
        return analysis.stats.indices.map(value).reduce(0, +) / n
    }

    private var barWidth: CGFloat { (560 / CGFloat(max(analysis.turns.count, 1))).clamped(3, 28) }

    private var xTicks: [Int] {
        let step = analysis.turns.count <= 30 ? 1 : 5
        return Array(stride(from: 0, to: analysis.turns.count, by: step))
    }

    private func index(at location: CGPoint, _ proxy: ChartProxy, _ geo: GeometryProxy) -> Int? {
        guard let frame = proxy.plotFrame else { return nil }
        let x = location.x - geo[frame].origin.x
        guard let v: Double = proxy.value(atX: x) else { return nil }
        let i = Int(v.rounded())
        return analysis.turns.indices.contains(i) ? i : nil
    }

    private func callout(_ i: Int) -> some View {
        let (t, s) = (analysis.turns[i], analysis.stats[i])
        return VStack(alignment: .leading, spacing: 2) {
            Text("Turn \(t.number) · \(t.side.name)")
                .font(.caption.weight(.semibold))
                .foregroundStyle(Theme.side(t.side))
            Text("\(s.edgeMax.degrees) · \(String(format: "%.2f", s.gMax)) g · \(String(format: "%.1f", t.duration)) s")
                .font(.caption)
                .monospacedDigit()
        }
        .padding(.horizontal, 10)
        .padding(.vertical, 6)
        .background(.regularMaterial, in: .rect(cornerRadius: 8))
    }
}

// MARK: - Edge profile

/// Mean edge angle through the turn per side, with ±1 SD bands, and the selected turn.
struct ProfileCard: View {
    let analysis: Analysis
    let selectedTurn: Int

    private struct Point: Identifiable {
        var side: String, progress: Double, mean: Double, low: Double, high: Double
        var id: String { "\(side)\(progress)" }
    }

    var body: some View {
        Card("Edge Through the Turn", symbol: "waveform.path.ecg", color: Theme.edge) {
            Chart {
                ForEach(points) { p in
                    AreaMark(x: .value("Progress", p.progress), yStart: .value("Low", p.low), yEnd: .value("High", p.high))
                        .foregroundStyle(by: .value("Side", p.side))
                        .opacity(0.18)
                        .interpolationMethod(.catmullRom)
                }
                ForEach(points) { p in
                    LineMark(x: .value("Progress", p.progress), y: .value("Edge", p.mean), series: .value("Series", p.side))
                        .foregroundStyle(by: .value("Side", p.side))
                        .lineStyle(StrokeStyle(lineWidth: 2.5))
                        .interpolationMethod(.catmullRom)
                }
                let turn = analysis.turns[selectedTurn]
                ForEach(0..<turnSamples, id: \.self) { k in
                    LineMark(x: .value("Progress", progress(k)), y: .value("Edge", turn.edge[k]), series: .value("Series", "Selected"))
                        .foregroundStyle(Color.primary.opacity(0.8))
                        .lineStyle(StrokeStyle(lineWidth: 1.5, dash: [4, 3]))
                        .interpolationMethod(.catmullRom)
                }
            }
            .chartForegroundStyleScale(sideScale)
            .chartYScale(domain: 0...analysis.edgeAxisTop)
            .chartXAxis {
                AxisMarks(values: [0, 50, 100]) { v in
                    AxisValueLabel(["start", "turn progress", "end"][(v.as(Int.self) ?? 0) / 50])
                }
            }
            .chartYAxis { AxisMarks(position: .leading, values: .automatic(desiredCount: 4)) { v in
                AxisGridLine(); AxisValueLabel("\(v.as(Int.self) ?? 0)°")
            } }
            .chartLegend(.hidden)
            .frame(height: 180)
            HStack(spacing: 12) {
                LegendItem(color: Theme.left, label: "Left (\(count(.left)))")
                LegendItem(color: Theme.right, label: "Right (\(count(.right)))")
                LegendItem(color: .primary, label: "Turn \(analysis.turns[selectedTurn].number)", dashed: true)
            }
        }
    }

    private func progress(_ k: Int) -> Double { Double(k) / Double(turnSamples - 1) * 100 }
    private func count(_ side: Side) -> Int { analysis.turns.filter { $0.side == side }.count }

    private var points: [Point] {
        Side.allCases.flatMap { side -> [Point] in
            let group = analysis.turns.filter { $0.side == side }
            guard !group.isEmpty else { return [] }
            let n = Double(group.count)
            return (0..<turnSamples).map { k in
                let mean = group.map { $0.edge[k] }.reduce(0, +) / n
                let sd = (group.map { pow($0.edge[k] - mean, 2) }.reduce(0, +) / n).squareRoot()
                return Point(side: side.name, progress: progress(k), mean: mean, low: max(mean - sd, 0), high: mean + sd)
            }
        }
    }
}

// MARK: - Edge vs load

/// Max edge against peak load per turn, compared with a balanced carve (1 / cos edge).
struct EdgeLoadCard: View {
    let analysis: Analysis
    @Binding var selectedTurn: Int

    var body: some View {
        let top = max(analysis.peakG, 2.2) * 1.1
        Card("Edge vs Load", symbol: "circle.grid.cross.fill", color: Theme.load) {
            Chart {
                ForEach(balanced(top: top), id: \.0) { e, g in
                    LineMark(x: .value("Edge", e), y: .value("Load", g), series: .value("Series", "Balanced"))
                        .foregroundStyle(Color.gray)
                        .lineStyle(StrokeStyle(lineWidth: 1.2, dash: [5, 4]))
                }
                ForEach(analysis.turns.indices, id: \.self) { i in
                    PointMark(x: .value("Edge", analysis.stats[i].edgeMax), y: .value("Load", analysis.stats[i].gMax))
                        .foregroundStyle(by: .value("Side", analysis.turns[i].side.name))
                        .symbolSize(i == selectedTurn ? 110 : 50)
                }
                PointMark(x: .value("Edge", analysis.stats[selectedTurn].edgeMax), y: .value("Load", analysis.stats[selectedTurn].gMax))
                    .symbol { Circle().strokeBorder(Color.primary, lineWidth: 2).frame(width: 18, height: 18) }
            }
            .chartForegroundStyleScale(sideScale)
            .chartXScale(domain: 0...max(analysis.edgeAxisTop, 40))
            .chartYScale(domain: 0.8...top)
            .chartXAxis { AxisMarks(values: .automatic(desiredCount: 5)) { v in
                AxisGridLine(); AxisValueLabel("\(v.as(Int.self) ?? 0)°")
            } }
            .chartYAxis { AxisMarks(position: .leading, values: .stride(by: 0.5)) { v in
                AxisGridLine(); AxisValueLabel(String(format: "%.1fg", v.as(Double.self) ?? 0))
            } }
            .chartLegend(.hidden)
            .chartOverlay { proxy in
                GeometryReader { geo in
                    Rectangle().fill(.clear).contentShape(.rect)
                        .onTapGesture { location in
                            if let i = nearest(location, proxy, geo) { selectedTurn = i }
                        }
                }
            }
            .frame(height: 180)
            HStack(spacing: 12) {
                LegendItem(color: Theme.left, label: "Left")
                LegendItem(color: Theme.right, label: "Right")
                LegendItem(color: .gray, label: "Balanced carve", dashed: true)
            }
        }
    }

    private func balanced(top: Double) -> [(Double, Double)] {
        (0...80).map { (Double($0), balancedLoad(Double($0))) }.filter { $0.1 <= top && $0.0 <= max(analysis.edgeAxisTop, 40) }
    }

    private func nearest(_ location: CGPoint, _ proxy: ChartProxy, _ geo: GeometryProxy) -> Int? {
        guard let frame = proxy.plotFrame else { return nil }
        let origin = geo[frame].origin
        let p = CGPoint(x: location.x - origin.x, y: location.y - origin.y)
        return analysis.stats.indices
            .compactMap { i -> (Int, CGFloat)? in
                guard let s = proxy.position(for: (x: analysis.stats[i].edgeMax, y: analysis.stats[i].gMax)) else { return nil }
                return (i, hypot(s.x - p.x, s.y - p.y))
            }
            .filter { $0.1 < 12 }
            .min { $0.1 < $1.1 }?.0
    }
}

// MARK: - Left vs right

struct BalanceCard: View {
    let analysis: Analysis

    private struct Row {
        var label: String
        var value: (Turn, TurnStats) -> Double
        var format: (Double) -> String
    }

    private let rows: [Row] = [
        Row(label: "Max Edge", value: { $1.edgeMax }, format: { $0.degrees }),
        Row(label: "Peak Load", value: { $1.gMax }, format: { String(format: "%.2f g", $0) }),
        Row(label: "Duration", value: { t, _ in t.duration }, format: { String(format: "%.1f s", $0) }),
        Row(label: "Edge Build-Up", value: { $1.buildup * 100 }, format: { "\(Int($0.rounded())) %" }),
    ]

    var body: some View {
        Card("Left vs Right", symbol: "arrow.left.arrow.right", color: Theme.right) {
            VStack(spacing: 14) {
                ForEach(rows.indices, id: \.self) { k in
                    let row = rows[k]
                    let (l, r) = (mean(.left, row.value), mean(.right, row.value))
                    let top = max(l ?? 0, r ?? 0, 1e-6)
                    VStack(spacing: 4) {
                        Text(row.label).font(.caption).foregroundStyle(.secondary)
                        HStack(spacing: 4) {
                            bar(l, top: top, color: Theme.left, format: row.format, leading: true)
                            bar(r, top: top, color: Theme.right, format: row.format, leading: false)
                        }
                    }
                }
                HStack {
                    Label("Left", systemImage: "arrowtriangle.left.fill").foregroundStyle(Theme.left)
                    Spacer()
                    Label("Right", systemImage: "arrowtriangle.right.fill").labelStyle(TrailingIconLabelStyle()).foregroundStyle(Theme.right)
                }
                .font(.caption.weight(.semibold))
            }
        }
    }

    private func mean(_ side: Side, _ f: (Turn, TurnStats) -> Double) -> Double? {
        let values = zip(analysis.turns, analysis.stats).filter { $0.0.side == side }.map(f)
        return values.isEmpty ? nil : values.reduce(0, +) / Double(values.count)
    }

    private func bar(_ value: Double?, top: Double, color: Color, format: @escaping (Double) -> String, leading: Bool) -> some View {
        GeometryReader { geo in
            if let value {
                let width = max((geo.size.width - 56) * value / top, 2)
                HStack(spacing: 6) {
                    if leading { Spacer(minLength: 0) }
                    if leading { Text(format(value)).monospacedDigit() }
                    RoundedRectangle(cornerRadius: 4).fill(color.gradient).frame(width: width)
                    if !leading { Text(format(value)).monospacedDigit() }
                    if !leading { Spacer(minLength: 0) }
                }
                .font(.caption.weight(.medium))
            }
        }
        .frame(height: 16)
    }
}

private struct TrailingIconLabelStyle: LabelStyle {
    func makeBody(configuration: Configuration) -> some View {
        HStack(spacing: 4) { configuration.title; configuration.icon }
    }
}

// MARK: - Insights

struct InsightsCard: View {
    let analysis: Analysis

    private struct Insight: Identifiable {
        var symbol: String, color: Color, title: String, text: String
        var id: String { title }
    }

    var body: some View {
        Card("Insights", symbol: "lightbulb.fill", color: .yellow) {
            VStack(alignment: .leading, spacing: 12) {
                ForEach(insights) { item in
                    HStack(alignment: .top, spacing: 10) {
                        Image(systemName: item.symbol)
                            .font(.callout.weight(.semibold))
                            .foregroundStyle(item.color)
                            .frame(width: 22)
                        VStack(alignment: .leading, spacing: 2) {
                            Text(item.title).font(.callout.weight(.semibold))
                            Text(item.text).font(.callout).foregroundStyle(.secondary)
                                .fixedSize(horizontal: false, vertical: true)
                        }
                    }
                }
            }
        }
    }

    private var insights: [Insight] {
        let turns = analysis.turns, stats = analysis.stats
        let all = Array(turns.indices)
        func mean(_ f: (Int) -> Double, _ idx: [Int]) -> Double { idx.map(f).reduce(0, +) / Double(max(idx.count, 1)) }
        func sd(_ f: (Int) -> Double) -> Double {
            let m = mean(f, all)
            return (all.map { pow(f($0) - m, 2) }.reduce(0, +) / Double(all.count)).squareRoot()
        }
        let edge = { (i: Int) in stats[i].edgeMax }
        let left = all.filter { turns[$0].side == .left }, right = all.filter { turns[$0].side == .right }

        var items: [Insight] = []
        if !left.isEmpty && !right.isEmpty {
            let d = mean(edge, right) - mean(edge, left)
            if abs(d) < 3 {
                items.append(Insight(symbol: "checkmark.seal.fill", color: .green, title: "Balanced",
                                     text: "Left and right max edge within \(abs(d).degrees)."))
            } else {
                let (strong, weak) = d > 0 ? ("Right", "left") : ("Left", "right")
                items.append(Insight(symbol: "scalemass.fill", color: Theme.right, title: "Asymmetry",
                                     text: "\(strong) turns carry \(abs(d).degrees) more edge: your \(weak) turns have room to tip further."))
            }
        }
        let best = all.max { edge($0) < edge($1) } ?? 0
        items.append(Insight(symbol: "star.fill", color: .yellow, title: "Best Turn",
                             text: "Turn \(turns[best].number): \(edge(best).degrees) edge at \(String(format: "%.2f", stats[best].gMax)) g peak."))
        items.append(Insight(symbol: "chart.line.flattrend.xyaxis", color: Theme.edge, title: "Consistency",
                             text: "Max edge varies ±\(sd(edge).degrees) between turns."))
        items.append(Insight(symbol: "arrow.up.right", color: Theme.left, title: "Edge Build-Up",
                             text: "80 % of max edge after \(Int((100 * mean({ stats[$0].buildup }, all)).rounded())) % of the turn. Earlier means a rounder, more progressive initiation."))
        items.append(Insight(symbol: "metronome.fill", color: Theme.time, title: "Rhythm",
                             text: String(format: "%.1f s per turn (±%.1f s), fall line at %.0f %%.",
                                          mean({ turns[$0].duration }, all), sd { turns[$0].duration }, 100 * mean({ stats[$0].apexFrac }, all))))
        let low = all.filter { stats[$0].gMax < 0.85 * balancedLoad(edge($0)) }.count
        if low > 0 {
            items.append(Insight(symbol: "exclamationmark.triangle.fill", color: .red, title: "Low Load",
                                 text: "\(low) of \(turns.count) turns are well below the balanced-carve load: edge without pressure (tipping or skidding)."))
        }
        return items
    }
}
