import SwiftUI

/// Colours, following Health's idea of one colour per category of data.
enum Theme {
    static let left = Color(red: 0.19, green: 0.69, blue: 0.86)   // cyan
    static let right = Color(red: 1.0, green: 0.58, blue: 0.0)    // orange
    static let load = Color(red: 1.0, green: 0.18, blue: 0.33)    // pink, like heart data
    static let edge = Color(red: 0.35, green: 0.34, blue: 0.84)   // indigo
    static let time = Color(red: 0.2, green: 0.78, blue: 0.35)    // green
    static let insight = Color.accentColor

    static func side(_ side: Side) -> Color { side == .left ? left : right }

    /// Top of the edge angle colour scale [deg].
    static let edgeScaleMax = 75.0

    /// Edge angle colour scale, from cool (flat ski) to hot (deep carve).
    static func edgeRGB(_ deg: Double) -> RGB {
        let stops: [RGB] = [
            RGB(0.36, 0.42, 0.95), RGB(0.18, 0.75, 0.90), RGB(0.30, 0.85, 0.45),
            RGB(1.00, 0.80, 0.10), RGB(1.00, 0.45, 0.10), RGB(0.95, 0.15, 0.30),
        ]
        let x = (deg / edgeScaleMax).clamped(0, 1) * Double(stops.count - 1)
        let i = min(Int(x), stops.count - 2)
        return stops[i].mix(stops[i + 1], x - Double(i))
    }

    static func edgeColor(_ deg: Double) -> Color { edgeRGB(deg).color }

    static var edgeGradient: Gradient {
        Gradient(colors: stride(from: 0, through: edgeScaleMax, by: edgeScaleMax / 10).map(edgeColor))
    }
}

/// Plain RGB value that can be mixed (used by the canvas renderers).
struct RGB {
    var r, g, b: Double
    init(_ r: Double, _ g: Double, _ b: Double) { (self.r, self.g, self.b) = (r, g, b) }
    func mix(_ o: RGB, _ f: Double) -> RGB { RGB(r + (o.r - r) * f, g + (o.g - g) * f, b + (o.b - b) * f) }
    func scaled(_ k: Double) -> RGB { RGB(r * k, g * k, b * k) }
    var color: Color { Color(red: r, green: g, blue: b) }
}

// MARK: - Formatting

extension Double {
    var degrees: String { "\(Int(rounded()))°" }
}

func formatDuration(_ seconds: Double) -> String {
    let s = Int(seconds.rounded())
    return s >= 60 ? "\(s / 60):\(String(format: "%02d", s % 60))" : "\(s) s"
}
