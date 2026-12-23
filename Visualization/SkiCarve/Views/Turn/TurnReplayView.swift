import SwiftUI

/// Turn by turn analysis: 3D slow motion, the ski from behind and the turn profile.
struct TurnReplayView: View {
    let analysis: Analysis
    @Binding var selectedTurn: Int
    @State private var player = TurnPlayer()
    @State private var lastDrag: CGSize = .zero
    @State private var lastMagnification = 1.0

    private var turn: Turn { analysis.turns[selectedTurn] }
    private var stats: TurnStats { analysis.stats[selectedTurn] }

    var body: some View {
        VStack(spacing: 12) {
            TurnStrip(analysis: analysis, selectedTurn: $selectedTurn)

            HStack(alignment: .top, spacing: 16) {
                VStack(spacing: 16) {
                    sceneArea
                        .frame(minHeight: 320)
                    TurnProfileCard(analysis: analysis, index: selectedTurn, player: player)
                }
                VStack(spacing: 16) {
                    TurnMetricsCard(turn: turn, stats: stats)
                    Card("From Behind", symbol: "figure.skiing.crosscountry", color: Theme.side(turn.side)) {
                        SkiGauge(edge: player.state.edge, g: player.state.g, side: turn.side, gTop: analysis.gTop)
                            .frame(height: 130)
                    }
                    Card("Path", symbol: "point.topleft.down.to.point.bottomright.curvepath.fill", color: Theme.time) {
                        TrackMap(track: turnTrack, turns: [turn], selected: -1, hovered: nil, replay: player.time)
                            .frame(maxHeight: .infinity)
                    }
                    .frame(maxHeight: .infinity)
                }
                .frame(width: 320)
            }
        }
        .padding(20)
        .onAppear { player.load(selectedTurn, of: analysis) }
        .onChange(of: selectedTurn) { player.load(selectedTurn, of: analysis) }
        .task {
            var last = Date.now
            while !Task.isCancelled {
                try? await Task.sleep(for: .milliseconds(16))
                let now = Date.now
                player.advance(by: now.timeIntervalSince(last))
                last = now
            }
        }
        .background {
            // Keyboard: ← → turn, space play/pause, C camera.
            SwiftUI.Group {
                Button("Previous Turn") { step(-1) }.keyboardShortcut(.leftArrow, modifiers: [])
                Button("Next Turn") { step(1) }.keyboardShortcut(.rightArrow, modifiers: [])
                Button("Play/Pause") { player.isPlaying.toggle() }.keyboardShortcut(.space, modifiers: [])
                Button("Camera") { player.nextCamera() }.keyboardShortcut("c", modifiers: [])
            }
            .opacity(0)
            .accessibilityHidden(true)
        }
    }

    /// The selected turn alone as a track, for the top-down path.
    private var turnTrack: Track {
        let k = player.kinematics
        let points = k.t.indices.map { TrackPoint(t: k.t[$0], u: k.u[$0], v: k.v[$0], edge: k.edge[$0], turn: 0) }
        return Track(turnStart: [0, player.duration], points: points)
    }

    private func step(_ d: Int) {
        let n = analysis.turns.count
        withAnimation(.snappy) { selectedTurn = (selectedTurn + d + n) % n }
    }

    private var sceneArea: some View {
        SlopeScene(kinematics: player.kinematics, phase: player.phase, slopeDeg: turn.slope, side: turn.side,
                   camera: player.camera, orbit: player.orbit)
            .gesture(DragGesture(minimumDistance: 2)
                .onChanged { value in
                    let t = value.translation
                    player.drag(by: CGSize(width: t.width - lastDrag.width, height: t.height - lastDrag.height))
                    lastDrag = t
                }
                .onEnded { _ in lastDrag = .zero })
            .gesture(MagnifyGesture()
                .onChanged { value in
                    player.zoom(by: value.magnification / lastMagnification)
                    lastMagnification = value.magnification
                }
                .onEnded { _ in lastMagnification = 1 })
            .overlay(alignment: .topLeading) { LiveReadout(state: player.state, phase: player.phase, apex: stats.apexFrac) }
            .overlay(alignment: .topTrailing) {
                Picker("Camera", selection: $player.camera) {
                    ForEach(CameraMode.allCases) { Text($0.rawValue).tag($0) }
                }
                .pickerStyle(.segmented)
                .labelsHidden()
                .frame(width: 200)
                .padding(12)
                .help(player.camera == .orbit ? "Drag to rotate, pinch to zoom (C)" : "Drag the view to look around (C)")
            }
            .overlay(alignment: .bottom) {
                VStack(spacing: 6) {
                    if turn.heading == nil {
                        Text("Heading reconstructed (old export)")
                            .font(.caption2)
                            .foregroundStyle(.secondary)
                    }
                    TransportBar(player: player, turn: turn, apex: stats.apexFrac)
                }
                .padding(14)
            }
            .environment(\.colorScheme, .light)  // the snow scene is always light
            .clipShape(.rect(cornerRadius: 16))
    }
}

// MARK: - Turn strip

/// All turns as small chips; the bar height shows the max edge.
private struct TurnStrip: View {
    let analysis: Analysis
    @Binding var selectedTurn: Int
    @State private var width: CGFloat = 0

    var body: some View {
        HStack(spacing: 8) {
            Button("Previous", systemImage: "chevron.left") { step(-1) }
                .labelStyle(.iconOnly)
                .buttonStyle(.glass)
                .buttonBorderShape(.circle)
            ScrollViewReader { scroller in
                ScrollView(.horizontal) {
                    HStack(spacing: 5) {
                        ForEach(analysis.turns.indices, id: \.self) { i in
                            chip(i).id(i)
                        }
                    }
                    .padding(.vertical, 2)
                    .padding(.horizontal, 2)
                    .frame(minWidth: width)  // centred while all turns fit
                }
                .scrollIndicators(.never)
                .onGeometryChange(for: CGFloat.self) { $0.size.width } action: { width = $0 }
                .onChange(of: selectedTurn, initial: true) {
                    withAnimation(.snappy) { scroller.scrollTo(selectedTurn, anchor: .center) }
                }
            }
            Button("Next", systemImage: "chevron.right") { step(1) }
                .labelStyle(.iconOnly)
                .buttonStyle(.glass)
                .buttonBorderShape(.circle)
        }
    }

    private func step(_ d: Int) {
        let n = analysis.turns.count
        withAnimation(.snappy) { selectedTurn = (selectedTurn + d + n) % n }
    }

    private func chip(_ i: Int) -> some View {
        let (turn, s) = (analysis.turns[i], analysis.stats[i])
        let active = i == selectedTurn
        return Button {
            withAnimation(.snappy) { selectedTurn = i }
        } label: {
            VStack(spacing: 4) {
                Text("\(turn.number)")
                    .font(.caption2.weight(active ? .bold : .medium))
                    .foregroundStyle(active ? .primary : .secondary)
                Spacer(minLength: 0)
                RoundedRectangle(cornerRadius: 2)
                    .fill(Theme.side(turn.side).opacity(active ? 1 : 0.55))
                    .frame(width: 18, height: max(s.edgeMax / 90, 0.05) * 22)
            }
            .padding(.vertical, 5)
            .frame(width: 36, height: 46)
            .background(active ? AnyShapeStyle(.tint.opacity(0.18)) : AnyShapeStyle(.background), in: .rect(cornerRadius: 8))
            .overlay {
                if active { RoundedRectangle(cornerRadius: 8).strokeBorder(.tint, lineWidth: 1.5) }
            }
        }
        .buttonStyle(.plain)
        .help("Turn \(turn.number) · \(turn.side.name) · \(s.edgeMax.degrees)")
    }
}

// MARK: - Scene overlays

private struct LiveReadout: View {
    var state: KinematicState
    var phase: Double
    var apex: Double

    var body: some View {
        VStack(alignment: .leading, spacing: 2) {
            Text(phaseName)
                .font(.subheadline.weight(.semibold))
                .foregroundStyle(.secondary)
            Text(state.edge.degrees)
                .font(.system(size: 44, weight: .bold, design: .rounded))
                .foregroundStyle(Theme.edgeColor(state.edge))
                .monospacedDigit()
            Metric(value: String(format: "%.2f", state.g), unit: "g", size: 20)
                .foregroundStyle(Theme.load)
            Text(headingText)
                .font(.caption)
                .foregroundStyle(.secondary)
        }
        .padding(14)
        .glassEffect(.regular, in: .rect(cornerRadius: 14))
        .padding(12)
    }

    private var phaseName: String {
        phase < apex - 0.15 ? "Initiation" : phase <= apex + 0.15 ? "Fall Line" : "Completion"
    }

    private var headingText: String {
        let h = state.psi * 180 / .pi  // + = towards the skier's right
        return abs(h) < 5 ? "Along the fall line" : "\(abs(h).degrees) \(h > 0 ? "right" : "left") of the fall line"
    }
}

private struct TransportBar: View {
    @Bindable var player: TurnPlayer
    var turn: Turn
    var apex: Double

    var body: some View {
        HStack(spacing: 12) {
            Button {
                player.isPlaying.toggle()
            } label: {
                Image(systemName: player.isPlaying ? "pause.fill" : "play.fill")
                    .contentTransition(.symbolEffect(.replace))
                    .frame(width: 16, height: 16)
            }
            .buttonStyle(.glassProminent)
            .buttonBorderShape(.circle)
            .help("Play / pause (space)")

            Timeline(turn: turn, apex: apex, phase: player.phase) { player.scrub(to: $0) }
                .frame(height: 24)

            Text(String(format: "%.2f / %.2f s", player.time, turn.duration))
                .font(.callout.monospacedDigit())
                .foregroundStyle(.secondary)
                .fixedSize()

            Picker("Speed", selection: $player.speed) {
                Text("0.1×").tag(0.1)
                Text("¼×").tag(0.25)
                Text("½×").tag(0.5)
                Text("1×").tag(1.0)
            }
            .pickerStyle(.segmented)
            .labelsHidden()
            .frame(width: 170)
        }
        .padding(.horizontal, 12)
        .padding(.vertical, 8)
        .glassEffect(.regular, in: .capsule)
    }
}

/// Scrubbable timeline coloured by the edge angle along the turn; the tick marks the fall line.
private struct Timeline: View {
    var turn: Turn
    var apex: Double
    var phase: Double
    var scrub: (Double) -> Void

    var body: some View {
        GeometryReader { geo in
            let w = geo.size.width - 14
            let x = { (p: Double) in 7 + p * w }
            ZStack(alignment: .leading) {
                Capsule()
                    .fill(LinearGradient(stops: stops, startPoint: .leading, endPoint: .trailing))
                    .frame(height: 8)
                    .padding(.horizontal, 7)
                Rectangle().fill(.primary.opacity(0.5))
                    .frame(width: 1.5, height: 16)
                    .offset(x: x(apex))
                Circle().fill(.white)
                    .shadow(color: .black.opacity(0.25), radius: 2, y: 1)
                    .frame(width: 14, height: 14)
                    .offset(x: x(phase) - 7)
            }
            .frame(maxHeight: .infinity)
            .contentShape(.rect)
            .gesture(DragGesture(minimumDistance: 0).onChanged { v in scrub((v.location.x - 7) / w) })
        }
        .help("Scrub through the turn (the tick marks the fall line)")
    }

    private var stops: [Gradient.Stop] {
        (0...32).map { k in
            let f = Double(k) / 32
            let c = Theme.edgeColor(sample(turn.edge, f))
            return .init(color: f <= phase ? c : c.opacity(0.35), location: f)
        }
    }
}
