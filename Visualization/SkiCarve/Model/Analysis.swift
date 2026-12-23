import Foundation

/// Per-turn statistics.
nonisolated struct TurnStats: Sendable {
    var edgeMax: Double
    var gMax: Double
    var apexFrac: Double      // fall line position in the turn, 0..1
    var buildup: Double       // turn fraction until 80 % of the max edge is reached
    var turnAngle: Double?    // [deg] heading change over the turn
}

/// Interpolated values at one instant of a turn.
nonisolated struct KinematicState: Sendable {
    var u: Double, v: Double, psi: Double, edge: Double, g: Double
}

/// Dense, smoothed time series of one turn and its path on the slope plane.
///
/// u: lateral [m] (+ = skier's right facing downhill), v: downhill [m],
/// psi: heading from the fall line [rad] (+ = towards +u).
nonisolated struct Kinematics: Sendable {
    var t: [Double] = []
    var edge: [Double] = []
    var g: [Double] = []
    var psi: [Double] = []
    var u: [Double] = []
    var v: [Double] = []

    /// Values at turn phase p (0..1), linearly interpolated between samples.
    func at(_ p: Double) -> KinematicState {
        let n = t.count
        guard n >= 2 else { return KinematicState(u: 0, v: 0, psi: 0, edge: 0, g: 1) }
        let x = p.clamped(0, 1) * Double(n - 1)
        let i = min(Int(x.rounded(.down)), n - 2)
        let f = x - Double(i)
        func lerp(_ s: [Double]) -> Double { s[i] + (s[i + 1] - s[i]) * f }
        return KinematicState(u: lerp(u), v: lerp(v), psi: lerp(psi), edge: lerp(edge), g: lerp(g))
    }
}

nonisolated struct TrackPoint: Sendable {
    var t: Double, u: Double, v: Double, edge: Double
    var turn: Int
}

/// The whole run as one continuous top-down path: the turns' slope paths chained end to end.
nonisolated struct Track: Sendable {
    var turnStart: [Double] = [0]  // run time at which each turn starts [s], plus the total at the end
    var points: [TrackPoint] = []

    var total: Double { turnStart.last ?? 0 }

    /// Turn index and phase (0..1) at run time t.
    func at(_ t: Double) -> (turn: Int, phase: Double) {
        let n = turnStart.count - 1
        guard n > 0 else { return (0, 0) }
        let i = min(max(turnStart[..<n].partitionPoint { $0 <= t } - 1, 0), n - 1)
        let d = max(turnStart[i + 1] - turnStart[i], 1e-6)
        return (i, ((t - turnStart[i]) / d).clamped(0, 1))
    }

    /// Position on the track at run time t.
    func position(_ t: Double) -> (u: Double, v: Double) {
        let k = points.partitionPoint { $0.t < t }
        switch (k > 0 ? points[k - 1] : nil, k < points.count ? points[k] : nil) {
        case let (a?, b?):
            let f = ((t - a.t) / max(b.t - a.t, 1e-6)).clamped(0, 1)
            return (a.u + (b.u - a.u) * f, a.v + (b.v - a.v) * f)
        case let (p?, nil), let (nil, p?):
            return (p.u, p.v)
        case (nil, nil):
            return (0, 0)
        }
    }
}

/// Assumed constant speed for the path reconstruction [m/s]: the device measures no speed.
nonisolated let assumedSpeed = 8.0

/// A run with everything the views need, computed once when it is opened.
nonisolated struct Analysis: Sendable {
    var turns: [Turn]
    var stats: [TurnStats]
    /// Heading sign that makes + point to the skier's right (depends on the sensor mounting).
    var headingSign: Double
    var track: Track

    init(turns: [Turn]) {
        self.turns = turns
        let sign = Analysis.headingSign(turns)
        headingSign = sign
        stats = turns.map { Analysis.stats(for: $0, headingSign: sign) }

        var track = Track()
        var (u0, v0) = (0.0, 0.0)
        for (i, turn) in turns.enumerated() {
            let k = Analysis.kinematics(turn, headingSign: sign, samples: 60)
            let t0 = track.total
            for j in k.t.indices {
                track.points.append(TrackPoint(t: t0 + k.t[j], u: u0 + k.u[j], v: v0 + k.v[j], edge: k.edge[j], turn: i))
            }
            u0 += k.u.last ?? 0
            v0 += k.v.last ?? 0
            track.turnStart.append(t0 + turn.duration)
        }
        self.track = track
    }

    var bestEdge: Double { stats.map(\.edgeMax).max() ?? 0 }
    var peakG: Double { stats.map(\.gMax).max() ?? 0 }
    var meanEdge: Double { stats.isEmpty ? 0 : stats.map(\.edgeMax).reduce(0, +) / Double(stats.count) }
    /// Top of the edge angle axis used by charts [deg].
    var edgeAxisTop: Double { max(30, (bestEdge * 1.15 / 10).rounded(.up) * 10) }
    /// Top of the g scale used by charts and gauges.
    var gTop: Double { max(peakG, 2) }

    /// The yaw sign depends on how the sensor is mounted: choose it so that a right turn sweeps
    /// the heading from - to +.
    static func headingSign(_ turns: [Turn]) -> Double {
        let sweep = turns.compactMap { t in t.heading.map { t.side.sign * ($0[turnSamples - 1] - $0[0]) } }.reduce(0, +)
        return sweep < 0 ? -1 : 1
    }

    static func stats(for t: Turn, headingSign: Double) -> TurnStats {
        let edgeMax = t.edge.max() ?? 0
        let buildupK = t.edge.firstIndex { $0 >= 0.8 * edgeMax } ?? 0
        let last = Double(turnSamples - 1)
        return TurnStats(
            edgeMax: edgeMax,
            gMax: t.g.max() ?? 0,
            apexFrac: Double(t.apex) / last,
            buildup: Double(buildupK) / last,
            turnAngle: t.heading.map { abs(headingSign * ($0[turnSamples - 1] - $0[0])) }
        )
    }

    /// Dense time series of one turn with n samples. The path integrates the heading at `assumedSpeed`.
    /// Old exports without heading fall back to traverse -> fall line (apex) -> traverse.
    static func kinematics(_ turn: Turn, headingSign: Double, samples: Int) -> Kinematics {
        let n = max(samples, 2)
        let dur = turn.duration
        let phase = (0..<n).map { Double($0) / Double(n - 1) }
        let smoothing = max(n / 25, 1) | 1

        let edge = smooth(phase.map { sample(turn.edge, $0) }, smoothing)
        let g = smooth(phase.map { sample(turn.g, $0) }, smoothing)
        let psi: [Double]
        if let h = turn.heading {
            psi = smooth(phase.map { (headingSign * sample(h, $0)) * .pi / 180 }, smoothing)
        } else {
            let edgeMean = turn.edge.reduce(0, +) / Double(turnSamples)
            let psiMax = (25 + 0.6 * edgeMean).clamped(30, 70) * .pi / 180  // deeper edge -> rounder turn
            let apex = Double(turn.apex) / Double(turnSamples - 1)
            psi = phase.map { -turn.side.sign * psiMax * cos(.pi * warp($0, apex: apex)) }
        }

        let dt = dur / Double(n - 1)
        var u = [Double](repeating: 0, count: n), v = u
        for i in 1..<n {
            u[i] = u[i - 1] + assumedSpeed * sin(psi[i - 1]) * dt
            v[i] = v[i - 1] + assumedSpeed * cos(psi[i - 1]) * dt
        }
        return Kinematics(t: phase.map { $0 * dur }, edge: edge, g: g, psi: psi, u: u, v: v)
    }
}

/// Linear interpolation of a per-turn series at phase p (0..1).
nonisolated func sample(_ series: [Double], _ p: Double) -> Double {
    let k = p.clamped(0, 1) * Double(series.count - 1)
    let i = min(Int(k.rounded(.down)), series.count - 2)
    return series[i] + (series[i + 1] - series[i]) * (k - Double(i))
}

/// g of a clean, balanced carve with the body inclined like the ski: 1 / cos(edge).
nonisolated func balancedLoad(_ edgeDeg: Double) -> Double {
    1 / max(cos(edgeDeg * .pi / 180), 0.05)
}

/// Map turn phase 0..1 so that 0.5 (fall line) lands on the apex.
nonisolated private func warp(_ p: Double, apex: Double) -> Double {
    let a = apex.clamped(1e-3, 1 - 1e-3)
    return p <= a ? 0.5 * p / a : 0.5 + 0.5 * (p - a) / (1 - a)
}

/// Moving average with edge padding.
nonisolated private func smooth(_ x: [Double], _ k: Int) -> [Double] {
    let half = k / 2
    let n = x.count
    return (0..<n).map { i in
        (-half...half).map { x[min(max(i + $0, 0), n - 1)] }.reduce(0, +) / Double(2 * half + 1)
    }
}

extension Comparable {
    nonisolated func clamped(_ lo: Self, _ hi: Self) -> Self { min(max(self, lo), hi) }
}

extension Collection {
    /// Index of the first element for which `predicate` is false (elements must be partitioned).
    nonisolated func partitionPoint(_ predicate: (Element) -> Bool) -> Int {
        var lo = 0, hi = count
        while lo < hi {
            let mid = (lo + hi) / 2
            if predicate(self[index(startIndex, offsetBy: mid)]) { lo = mid + 1 } else { hi = mid }
        }
        return lo
    }
}
