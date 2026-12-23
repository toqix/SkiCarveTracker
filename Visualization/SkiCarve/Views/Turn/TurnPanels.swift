import Charts
import SwiftUI

/// Turn number, side and its key values.
struct TurnMetricsCard: View {
    let turn: Turn
    let stats: TurnStats

    var body: some View {
        Card("Turn \(turn.number)", symbol: turn.side == .left ? "arrow.turn.down.left" : "arrow.turn.down.right",
             color: Theme.side(turn.side)) {
            Text(turn.side.name)
                .font(.caption.weight(.semibold))
                .foregroundStyle(Theme.side(turn.side))
                .padding(.horizontal, 8)
                .padding(.vertical, 2)
                .background(Theme.side(turn.side).opacity(0.15), in: .capsule)
        } content: {
            HStack(alignment: .firstTextBaseline, spacing: 18) {
                VStack(alignment: .leading, spacing: 0) {
                    Text("Max Edge").font(.caption).foregroundStyle(.secondary)
                    Metric(value: stats.edgeMax.degrees).foregroundStyle(Theme.edgeColor(stats.edgeMax))
                }
                VStack(alignment: .leading, spacing: 0) {
                    Text("Peak Load").font(.caption).foregroundStyle(.secondary)
                    Metric(value: String(format: "%.2f", stats.gMax), unit: "g").foregroundStyle(Theme.load)
                }
            }
            Divider()
            Grid(alignment: .leading, horizontalSpacing: 16, verticalSpacing: 6) {
                row("Duration", String(format: "%.2f s", turn.duration))
                row("Slope", turn.slope.degrees)
                row("Fall Line At", "\(Int((100 * stats.apexFrac).rounded())) %")
                row("Edge Build-Up", "\(Int((100 * stats.buildup).rounded())) %")
                row("Turned", stats.turnAngle.map(\.degrees) ?? "—")
            }
            .font(.callout)
        }
    }

    private func row(_ label: String, _ value: String) -> some View {
        GridRow {
            Text(label).foregroundStyle(.secondary)
            Text(value).fontWeight(.semibold).monospacedDigit()
                .gridColumnAlignment(.trailing)
                .frame(maxWidth: .infinity, alignment: .trailing)
        }
    }
}

/// Ski cross-section seen from behind, rolling about its inside edge.
struct SkiGauge: View {
    var edge: Double
    var g: Double
    var side: Side
    var gTop: Double

    var body: some View {
        HStack(spacing: 12) {
            Canvas { ctx, size in
                let scale = size.height / 1.6
                let origin = CGPoint(x: size.width * 0.5, y: size.height - 0.3 * scale)
                func to(_ x: Double, _ y: Double) -> CGPoint { CGPoint(x: origin.x + x * scale, y: origin.y - y * scale) }

                ctx.fill(Path(roundedRect: CGRect(x: 0, y: origin.y, width: size.width, height: size.height - origin.y), cornerRadius: 4),
                         with: .linearGradient(Gradient(colors: [Color(white: 0.93), Color(white: 0.85)]),
                                               startPoint: CGPoint(x: 0, y: origin.y), endPoint: CGPoint(x: 0, y: size.height)))

                let a = edge * .pi / 180
                let sgn = side.sign  // from behind: right turn -> inside edge on the right
                let (w, h) = (1.1, 0.11)
                let d = (-sgn * cos(a), sin(a))  // across the ski, away from the inside edge
                let nrm = (sgn * sin(a), cos(a))
                let p0 = (sgn * w / 2, 0.0)
                func pt(_ s: Double, _ t: Double) -> CGPoint { to(p0.0 + s * d.0 + t * nrm.0, p0.1 + s * d.1 + t * nrm.1) }

                var ski = Path()
                ski.addLines([pt(0, 0), pt(w, 0), pt(w, h), pt(0, h)])
                ski.closeSubpath()
                ctx.fill(ski, with: .color(Theme.side(side)))

                let (mid, knee) = (pt(w / 2, h), pt(w / 2, h + 0.8))
                ctx.stroke(Path { $0.move(to: mid); $0.addLine(to: knee) }, with: .color(.primary),
                           style: StrokeStyle(lineWidth: 5, lineCap: .round))
                ctx.fill(Path(ellipseIn: CGRect(x: knee.x - 9, y: knee.y - 9, width: 18, height: 18)), with: .color(.primary))

                // Angle arc at the inside edge.
                let center = to(p0.0, p0.1)
                var arc = Path()
                arc.addLines((0...20).map { k in
                    let t = a * Double(k) / 20
                    let ang = sgn > 0 ? .pi - t : t
                    return CGPoint(x: center.x + 0.42 * scale * cos(ang), y: center.y - 0.42 * scale * sin(ang))
                })
                ctx.stroke(arc, with: .color(.secondary), style: StrokeStyle(lineWidth: 1.3, dash: [3, 3]))
            }

            VStack(alignment: .leading, spacing: 4) {
                Text(edge.degrees)
                    .font(.system(size: 30, weight: .bold, design: .rounded))
                    .foregroundStyle(Theme.edgeColor(edge))
                    .monospacedDigit()
                Metric(value: String(format: "%.2f", g), unit: "g", size: 17)
                    .foregroundStyle(Theme.load)
                Gauge(value: ((g - 0.5) / (max(gTop, 2) - 0.5)).clamped(0, 1)) { EmptyView() }
                    .gaugeStyle(.accessoryLinearCapacity)
                    .tint(Theme.load)
                    .frame(width: 70)
            }
            .frame(width: 84, alignment: .leading)
        }
    }
}

/// Edge and load over the turn with the same-side average; tap or drag to scrub.
struct TurnProfileCard: View {
    let analysis: Analysis
    let index: Int
    let player: TurnPlayer

    var body: some View {
        let turn = analysis.turns[index]
        let apex = analysis.stats[index].apexFrac
        Card("Turn Profile", symbol: "waveform.path", color: Theme.side(turn.side)) {
            HStack(spacing: 12) {
                LegendItem(color: Theme.side(turn.side), label: "This turn")
                LegendItem(color: .gray, label: "\(turn.side.name) average", dashed: true)
                Text("Drag to scrub")
            }
            .font(.caption)
        } content: {
            HStack(alignment: .top, spacing: 20) {
                VStack(alignment: .leading, spacing: 10) {
                    Text("Edge").font(.caption.weight(.semibold)).foregroundStyle(.secondary)
                    chart(turn: turn, apex: apex, values: turn.edge, average: average(turn.side) { $0.edge },
                          color: Theme.side(turn.side), domain: 0...analysis.edgeAxisTop, label: { "\(Int($0))°" })
                }
                VStack(alignment: .leading, spacing: 10) {
                    Text("Load").font(.caption.weight(.semibold)).foregroundStyle(.secondary)
                    chart(turn: turn, apex: apex, values: turn.g, average: average(turn.side) { $0.g },
                          color: Theme.load, domain: 0.5...(analysis.gTop * 1.15), label: { String(format: "%.1f g", $0) })
                }
            }
            .frame(height: 130)
        }
    }

    private func average(_ side: Side, _ series: (Turn) -> [Double]) -> [Double] {
        let same = analysis.turns.filter { $0.side == side }
        return (0..<turnSamples).map { k in same.map { series($0)[k] }.reduce(0, +) / Double(max(same.count, 1)) }
    }

    private func chart(turn: Turn, apex: Double, values: [Double], average: [Double]?, color: Color,
                       domain: ClosedRange<Double>, label: @escaping (Double) -> String) -> some View {
        let x = { (k: Int) in Double(k) / Double(turnSamples - 1) }
        return Chart {
            ForEach(0..<turnSamples, id: \.self) { k in
                AreaMark(x: .value("Phase", x(k)), yStart: .value("Base", domain.lowerBound), yEnd: .value("Value", values[k]))
                    .foregroundStyle(color.opacity(0.15))
                    .interpolationMethod(.catmullRom)
                LineMark(x: .value("Phase", x(k)), y: .value("Value", values[k]), series: .value("Series", "Turn"))
                    .foregroundStyle(color)
                    .lineStyle(StrokeStyle(lineWidth: 2.2))
                    .interpolationMethod(.catmullRom)
            }
            if let average {
                ForEach(0..<turnSamples, id: \.self) { k in
                    LineMark(x: .value("Phase", x(k)), y: .value("Value", average[k]), series: .value("Series", "Average"))
                        .foregroundStyle(Color.gray)
                        .lineStyle(StrokeStyle(lineWidth: 1.2, dash: [4, 3]))
                        .interpolationMethod(.catmullRom)
                }
            }
            RuleMark(x: .value("Fall Line", apex))
                .foregroundStyle(Color.gray.opacity(0.6))
                .lineStyle(StrokeStyle(lineWidth: 1, dash: [2, 3]))
            RuleMark(x: .value("Now", player.phase))
                .foregroundStyle(Color.primary)
                .lineStyle(StrokeStyle(lineWidth: 1.5))
        }
        .chartXScale(domain: 0...1)
        .chartYScale(domain: domain)
        .chartXAxis(.hidden)
        .chartYAxis {
            AxisMarks(position: .leading, values: .automatic(desiredCount: 3)) { v in
                AxisGridLine()
                AxisValueLabel(label(v.as(Double.self) ?? 0))
            }
        }
        .chartOverlay { proxy in
            GeometryReader { geo in
                Rectangle().fill(.clear).contentShape(.rect)
                    .gesture(DragGesture(minimumDistance: 0).onChanged { v in
                        guard let frame = proxy.plotFrame else { return }
                        let px = v.location.x - geo[frame].origin.x
                        if let p: Double = proxy.value(atX: px) { player.scrub(to: p) }
                    })
            }
        }
    }
}
