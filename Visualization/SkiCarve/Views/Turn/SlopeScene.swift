import SwiftUI

/// One turn in 3D, drawn in a Canvas (perspective projection, painter's algorithm).
///
/// World: z up. The slope plane is spanned by X (lateral, + = skier's right facing downhill) and
/// D (downhill along the slope), tilted by the turn's slope angle. The ski rolls onto its inside
/// edge by the measured edge angle and points along the measured heading.
struct SlopeScene: View {
    var kinematics: Kinematics
    var phase: Double
    var slopeDeg: Double
    var side: Side
    var camera: CameraMode
    var orbit: Orbit

    static let background = RGB(0.83, 0.88, 0.94)
    private static let snow = RGB(0.97, 0.98, 1.0)
    private static let ink = RGB(0.16, 0.19, 0.26)

    private let radius = 7.0      // visible snow radius around the skier [m]
    private let skiLength = 1.7
    private let waist = 0.07      // half widths [m], about 2x real so the edge angle reads well
    private let tip = 0.11
    private let fovY = 0.85       // [rad]

    var body: some View {
        Canvas(rendersAsynchronously: false) { ctx, size in
            draw(&ctx, CGRect(origin: .zero, size: size))
        }
        .background(Self.background.color)
    }

    private func draw(_ ctx: inout GraphicsContext, _ rect: CGRect) {
        let k = kinematics
        guard k.t.count >= 2 else { return }
        let now = k.at(phase)
        let j = min(Int(phase.clamped(0, 1) * Double(k.t.count - 1)), k.t.count - 1)  // last passed sample
        let slope = SlopeBasis(deg: slopeDeg)
        let (cu, cv) = (now.u, now.v)
        let c = slope.p(cu, cv, 0)
        let s = side.sign
        let f = slope.x * sin(now.psi) + slope.d * cos(now.psi)  // ski forward
        let r = f.cross(slope.n)                                 // ski right

        let target = c + slope.n * 0.6
        let cam: Projector
        switch camera {
        case .chase:
            // Rear view, slightly from the inside of the turn, elevated above the slope.
            let (th, el) = (s * 15 * .pi / 180, 32.0 * .pi / 180)
            let back = -f * cos(th) + slope.n.cross(-f) * sin(th)
            cam = Projector(eye: target + (back * cos(el) + slope.n * sin(el)) * 5.5, target: target + f * 1.5,
                            up: V3(0, 0, 1), rect: rect, fovY: fovY)
        case .orbit:
            let o = orbit
            cam = Projector(eye: target + V3(cos(o.pitch) * cos(o.yaw), cos(o.pitch) * sin(o.yaw), sin(o.pitch)) * o.dist,
                            target: target, up: V3(0, 0, 1), rect: rect, fovY: fovY)
        case .top:
            // Downhill points up the screen, like in the chase view.
            cam = Projector(eye: c + slope.n * 10, target: c, up: slope.d, rect: rect, fovY: fovY)
        }

        func fade(_ du: Double, _ dv: Double) -> Double { smoothstep(radius * 0.45, radius, hypot(du, dv)) }
        func snowAt(_ du: Double, _ dv: Double) -> RGB { Self.snow.mix(Self.background, fade(du, dv)) }

        // Snow patch on a world-aligned 1 m grid, so it scrolls with the skier.
        let (u0, v0) = ((cu - radius).rounded(.down), (cv - radius).rounded(.down))
        let cells = Int(2 * radius) + 2
        for a in 0..<cells {
            for b in 0..<cells {
                let (u, v) = (u0 + Double(a), v0 + Double(b))
                let corners = [(u, v), (u + 1, v), (u + 1, v + 1), (u, v + 1)].compactMap { cam.project(slope.p($0.0, $0.1, 0)) }
                guard corners.count == 4 else { continue }
                var quad = Path()
                quad.addLines(corners)
                quad.closeSubpath()
                let color = snowAt(u + 0.5 - cu, v + 0.5 - cv).color
                ctx.fill(quad, with: .color(color))
                ctx.stroke(quad, with: .color(color), lineWidth: 0.6)  // hides seams between quads
            }
        }

        // Grid lines, drawn in 1 m pieces so they fade with the snow.
        func grid(_ p0: (Double, Double), _ p1: (Double, Double)) {
            let (mu, mv) = ((p0.0 + p1.0) / 2 - cu, (p0.1 + p1.1) / 2 - cv)
            let fd = fade(mu, mv)
            guard fd < 1, let a = cam.project(slope.p(p0.0, p0.1, 0)), let b = cam.project(slope.p(p1.0, p1.1, 0)) else { return }
            let color = snowAt(mu, mv).mix(RGB(0.44, 0.50, 0.60), 0.25 * (1 - fd))
            ctx.stroke(Path { $0.move(to: a); $0.addLine(to: b) }, with: .color(color.color), lineWidth: 1)
        }
        for a in 0...cells {
            for b in 0..<cells {
                let (line, seg) = (Double(a), Double(b))
                grid((u0 + line, v0 + seg), (u0 + line, v0 + seg + 1))  // along the fall line
                grid((u0 + seg, v0 + line), (u0 + seg + 1, v0 + line))  // across the slope
            }
        }

        // Fall line marker, on the outside of the turn.
        let (fu, fv) = (cu - s * 2.2, cv + 0.5)
        if let a = cam.project(slope.p(fu, fv, 0)), let b = cam.project(slope.p(fu, fv + 1.6, 0)) {
            let color = Color(red: 0.36, green: 0.42, blue: 0.52)
            arrow(&ctx, from: a, to: b, color: color)
            ctx.draw(Text("fall line").font(.caption2).foregroundStyle(color), at: a, anchor: .top)
        }

        // Path: whole turn as ghost, the carved part coloured by edge angle.
        let pts: [CGPoint?] = k.t.indices.map { i in
            hypot(k.u[i] - cu, k.v[i] - cv) < radius ? cam.project(slope.p(k.u[i], k.v[i], 0.01)) : nil
        }
        for i in 1..<pts.count {
            guard let a = pts[i - 1], let b = pts[i] else { continue }
            let (du, dv) = (k.u[i] - cu, k.v[i] - cv)
            let faded = snowAt(du, dv)
            let seg = Path { $0.move(to: a); $0.addLine(to: b) }
            if i <= j {
                let color = Theme.edgeRGB(k.edge[i]).mix(faded, smoothstep(0.6, 1, hypot(du, dv) / radius))
                ctx.stroke(seg, with: .color(color.color), style: StrokeStyle(lineWidth: 4.5, lineCap: .round))
            } else {
                ctx.stroke(seg, with: .color(faded.mix(RGB(0.42, 0.47, 0.56), 0.45).color), lineWidth: 1.5)
            }
        }
        // Carved part up to the skier's interpolated position (between two samples).
        if let a = pts[j], let b = cam.project(slope.p(cu, cv, 0.01)) {
            ctx.stroke(Path { $0.move(to: a); $0.addLine(to: b) }, with: .color(Theme.edgeColor(now.edge)),
                       style: StrokeStyle(lineWidth: 4.5, lineCap: .round))
        }

        // Ski frame: roll about the forward axis by the edge angle onto the inside edge.
        let phi = now.edge * .pi / 180
        let r2 = r * cos(phi) - slope.n * (s * sin(phi))
        let n2 = slope.n * cos(phi) + r * (s * sin(phi))
        let base = c + slope.n * (waist * sin(phi))  // inside edge stays on the snow
        let outline = skiOutline()
        func world(_ o: V3) -> V3 { base + f * o.x + r2 * o.y + n2 * o.z }

        // Shadow straight below the ski.
        let shadow = outline.compactMap { o -> CGPoint? in
            let w = world(o)
            return cam.project(w - slope.n * (w - c).dot(slope.n) + slope.n * 0.004)
        }
        fillOutline(&ctx, shadow, Color.black.opacity(0.18))

        // Ski top surface, shaded by its normal.
        let light = V3(0.3, -0.5, 1).normalized
        let shade = 0.55 + 0.45 * max(n2.dot(light), 0)
        let base3 = side == .left ? RGB(0.19, 0.69, 0.86) : RGB(1.0, 0.58, 0.0)
        let top = outline.compactMap { cam.project(world($0)) }
        if top.count == outline.count {
            fillOutline(&ctx, top, base3.scaled(shade).color)
            // Inside edge highlighted: the right edge points are the first half of the outline.
            let half = outline.count / 2
            let edgePoints = s > 0 ? Array(top[..<half]) : Array(top[half...]).reversed()
            var edge = Path()
            edge.addLines(edgePoints)
            ctx.stroke(edge, with: .color(Color(red: 1, green: 0.3, blue: 0.43)), lineWidth: 2.5)
        }

        // Skier: boot, body leaning like the ski, head.
        let body = [0.05, 0.3, 1.35, 1.6].map { cam.project(base + n2 * $0) }
        if let foot = body[0], let boot = body[1], let shoulder = body[2], let head = body[3] {
            let scale = cam.f / max(cam.depth(base), 0.1)  // pixels per metre at the skier
            ctx.stroke(Path { $0.move(to: foot); $0.addLine(to: boot) }, with: .color(Self.ink.color),
                       style: StrokeStyle(lineWidth: max(0.16 * scale, 4), lineCap: .round))
            ctx.stroke(Path { $0.move(to: boot); $0.addLine(to: shoulder) }, with: .color(Self.ink.mix(.init(1, 1, 1), 0.15).color),
                       style: StrokeStyle(lineWidth: max(0.09 * scale, 3), lineCap: .round))
            let hr = max(0.13 * scale, 4)
            ctx.fill(Path(ellipseIn: CGRect(x: head.x - hr, y: head.y - hr, width: 2 * hr, height: 2 * hr)), with: .color(Self.ink.color))
        }
    }

    private func arrow(_ ctx: inout GraphicsContext, from a: CGPoint, to b: CGPoint, color: Color) {
        let (dx, dy) = (b.x - a.x, b.y - a.y)
        let len = max(hypot(dx, dy), 1)
        let (ux, uy) = (dx / len, dy / len)
        let head = min(8, len * 0.4)
        var p = Path()
        p.move(to: a); p.addLine(to: b)
        p.move(to: CGPoint(x: b.x - head * (ux - uy * 0.6), y: b.y - head * (uy + ux * 0.6)))
        p.addLine(to: b)
        p.addLine(to: CGPoint(x: b.x - head * (ux + uy * 0.6), y: b.y - head * (uy - ux * 0.6)))
        ctx.stroke(p, with: .color(color), style: StrokeStyle(lineWidth: 2, lineCap: .round, lineJoin: .round))
    }

    /// Fills the ski outline given as right edge tail→tip followed by left edge tip→tail.
    private func fillOutline(_ ctx: inout GraphicsContext, _ points: [CGPoint], _ color: Color) {
        guard points.count > 2 else { return }
        var path = Path()
        path.addLines(points)
        path.closeSubpath()
        ctx.fill(path, with: .color(color))
    }

    /// Ski outline in ski coordinates (along, across, up) with sidecut, shovel and tail rise:
    /// the right edge from tail to tip, then the left edge from tip to tail.
    private func skiOutline() -> [V3] {
        let n = 24
        let (tip0, tail0) = (0.36 * skiLength, -0.42 * skiLength)
        let rightEdge = (0..<n).map { i -> V3 in
            let l = -skiLength / 2 + skiLength * Double(i) / Double(n - 1)
            let hw = waist + (tip - waist) * pow(2 * l / skiLength, 2)
            let z = l > tip0 ? 0.14 * pow((l - tip0) / (skiLength / 2 - tip0), 2)
                : l < tail0 ? 0.05 * pow((l - tail0) / (-skiLength / 2 - tail0), 2) : 0
            return V3(l, hw, z)
        }
        return rightEdge + rightEdge.reversed().map { V3($0.x, -$0.y, $0.z) }
    }
}

// MARK: - Geometry

private func smoothstep(_ e0: Double, _ e1: Double, _ x: Double) -> Double {
    let t = ((x - e0) / (e1 - e0)).clamped(0, 1)
    return t * t * (3 - 2 * t)
}

struct V3 {
    var x, y, z: Double
    init(_ x: Double, _ y: Double, _ z: Double) { (self.x, self.y, self.z) = (x, y, z) }
    func dot(_ o: V3) -> Double { x * o.x + y * o.y + z * o.z }
    func cross(_ o: V3) -> V3 { V3(y * o.z - z * o.y, z * o.x - x * o.z, x * o.y - y * o.x) }
    var normalized: V3 { self * (1 / max(dot(self).squareRoot(), 1e-9)) }
    static func + (a: V3, b: V3) -> V3 { V3(a.x + b.x, a.y + b.y, a.z + b.z) }
    static func - (a: V3, b: V3) -> V3 { V3(a.x - b.x, a.y - b.y, a.z - b.z) }
    static func * (a: V3, k: Double) -> V3 { V3(a.x * k, a.y * k, a.z * k) }
    static prefix func - (a: V3) -> V3 { a * -1 }
}

private struct SlopeBasis {
    var x, d, n: V3
    init(deg: Double) {
        let a = deg * .pi / 180
        (x, d, n) = (V3(1, 0, 0), V3(0, cos(a), -sin(a)), V3(0, sin(a), cos(a)))
    }
    func p(_ u: Double, _ v: Double, _ h: Double) -> V3 { x * u + d * v + n * h }
}

private struct Projector {
    var eye, right, up, fwd: V3
    var f: Double
    var center: CGPoint

    init(eye: V3, target: V3, up hint: V3, rect: CGRect, fovY: Double) {
        fwd = (target - eye).normalized
        right = fwd.cross(hint).normalized
        up = right.cross(fwd)
        self.eye = eye
        f = rect.height / 2 / tan(fovY / 2)
        center = CGPoint(x: rect.midX, y: rect.midY)
    }

    func depth(_ p: V3) -> Double { (p - eye).dot(fwd) }

    func project(_ p: V3) -> CGPoint? {
        let d = p - eye
        let z = d.dot(fwd)
        guard z > 0.05 else { return nil }
        return CGPoint(x: center.x + d.dot(right) / z * f, y: center.y - d.dot(up) / z * f)
    }
}
