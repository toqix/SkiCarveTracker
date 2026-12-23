import SwiftUI

/// The run seen from above, coloured by edge angle, with a replay at 2×.
struct TrackCard: View {
    let analysis: Analysis
    @Binding var selectedTurn: Int
    var openTurn: (Int) -> Void

    @State private var replay: Double?
    @State private var isPlaying = false
    @State private var hovered: Int?

    private static let replaySpeed = 2.0

    var body: some View {
        let total = analysis.track.total
        Card("Track", symbol: "map.fill", color: Theme.time) {
            HStack(spacing: 8) {
                if let replay {
                    Text("\(Int(replay)) / \(Int(total)) s")
                        .monospacedDigit()
                }
                Button {
                    if !isPlaying, (replay ?? total) >= total { replay = 0 }
                    isPlaying.toggle()
                } label: {
                    Image(systemName: isPlaying ? "pause.fill" : "play.fill")
                        .contentTransition(.symbolEffect(.replace))
                        .frame(width: 14)
                }
                .buttonStyle(.glass)
                .buttonBorderShape(.circle)
                .help("Replay the run (2×)")
            }
        } content: {
            TrackMap(track: analysis.track, turns: analysis.turns, selected: selectedTurn, hovered: hovered, replay: replay)
                .frame(minHeight: 360, maxHeight: .infinity)
                .contentShape(.rect)
                .onContinuousHover { phase in
                    if case .active(let p) = phase { hovered = turn(at: p) } else { hovered = nil }
                }
                .gesture(SpatialTapGesture(count: 2).onEnded { e in
                    if let t = turn(at: e.location) { openTurn(t) }
                }.exclusively(before: SpatialTapGesture().onEnded { e in
                    if let t = turn(at: e.location) { withAnimation(.snappy) { selectedTurn = t } }
                }))
                .onGeometryChange(for: CGSize.self) { $0.size } action: { size = $0 }
                .help(hovered.map { tooltip(for: $0) } ?? "")
            EdgeScaleLegend()
        }
        .task(id: isPlaying) {
            guard isPlaying else { return }
            var last = Date.now
            while !Task.isCancelled {
                try? await Task.sleep(for: .milliseconds(16))
                let now = Date.now
                let t = min((replay ?? 0) + now.timeIntervalSince(last) * Self.replaySpeed, total)
                last = now
                replay = t
                let turn = analysis.track.at(t).turn
                if turn != selectedTurn { selectedTurn = turn }
                if t >= total { isPlaying = false }
            }
        }
    }

    @State private var size: CGSize = .zero

    private func turn(at point: CGPoint) -> Int? {
        let layout = TrackMap.Layout(track: analysis.track, size: size)
        var best: (Int, CGFloat)?
        for p in analysis.track.points {
            let s = layout.point(p.u, p.v)
            let d = hypot(s.x - point.x, s.y - point.y)
            if d < 14, d < (best?.1 ?? .infinity) { best = (p.turn, d) }
        }
        return best?.0
    }

    private func tooltip(for i: Int) -> String {
        let (t, s) = (analysis.turns[i], analysis.stats[i])
        return "Turn \(t.number) · \(t.side.name) · \(s.edgeMax.degrees) · \(String(format: "%.2f", s.gMax)) g — double-click to open"
    }
}

/// Top-down drawing of the track. Skiing down the screen, the skier's right is screen left.
struct TrackMap: View {
    let track: Track
    let turns: [Turn]
    var selected: Int
    var hovered: Int?
    var replay: Double?

    /// Fits the track into the view, true to scale except that the lateral direction may be
    /// exaggerated up to 3x so that the arcs of a long, narrow run stay readable.
    struct Layout {
        var x0: Double, y0: Double
        var sx: Double, sy: Double
        var center: CGPoint

        init(track: Track, size: CGSize) {
            let rect = CGRect(origin: .zero, size: size).insetBy(dx: 28, dy: 14)
            let xs = track.points.map { -$0.u }, ys = track.points.map(\.v)
            let (minX, maxX) = (xs.min() ?? 0, xs.max() ?? 0)
            let (minY, maxY) = (ys.min() ?? 0, ys.max() ?? 1)
            x0 = (minX + maxX) / 2
            y0 = (minY + maxY) / 2
            let (xr, yr) = (max(maxX - minX, 1), max(maxY - minY, 1))
            let fit = min(rect.width / xr, rect.height / yr)
            sy = fit
            sx = min(rect.width / xr, fit * 3)
            center = CGPoint(x: rect.midX, y: rect.midY)
        }

        func point(_ u: Double, _ v: Double) -> CGPoint {
            CGPoint(x: center.x + (-u - x0) * sx, y: center.y + (v - y0) * sy)
        }
    }

    var body: some View {
        Canvas { ctx, size in
            let points = track.points
            guard !points.isEmpty else { return }
            let layout = Layout(track: track, size: size)
            let screen = points.map { layout.point($0.u, $0.v) }

            // Halos behind the selected and hovered turn.
            for (turn, alpha) in [(selected, 0.22), (hovered, 0.12)] {
                guard let turn else { continue }
                var halo = Path()
                halo.addLines(zip(screen, points).filter { $0.1.turn == turn }.map(\.0))
                ctx.stroke(halo, with: .color(.primary.opacity(alpha)), style: StrokeStyle(lineWidth: 12, lineCap: .round, lineJoin: .round))
            }

            for i in 1..<screen.count {
                var seg = Path()
                seg.move(to: screen[i - 1])
                seg.addLine(to: screen[i])
                let color = Theme.edgeColor((points[i - 1].edge + points[i].edge) / 2)
                ctx.stroke(seg, with: .color(color), style: StrokeStyle(lineWidth: 4.5, lineCap: .round))
            }

            // Turn numbers on the outside of each arc.
            let every = turns.count <= 40 ? 1 : 5
            for i in stride(from: 0, to: turns.count, by: every) {
                let sign = turns[i].side.sign
                let outside = zip(screen, points).filter { $0.1.turn == i }.map(\.0)
                    .max { sign * $0.x < sign * $1.x }
                guard let p = outside else { continue }
                let label = Text("\(turns[i].number)")
                    .font(.caption2.weight(i == selected ? .bold : .medium))
                    .foregroundStyle(i == selected ? Color.primary : Theme.side(turns[i].side))
                ctx.draw(label, at: CGPoint(x: p.x + sign * 14, y: p.y))
            }

            if let replay {
                let pos = track.position(replay)
                let p = layout.point(pos.u, pos.v)
                let dot = Path(ellipseIn: CGRect(x: p.x - 7, y: p.y - 7, width: 14, height: 14))
                ctx.fill(dot, with: .color(.white))
                ctx.stroke(dot, with: .color(.accentColor), lineWidth: 3)
            }
        }
    }
}
