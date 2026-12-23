import SwiftUI

/// Health-style card: coloured symbol and category title, optional accessory, then content.
struct Card<Content: View, Accessory: View>: View {
    var title: String
    var symbol: String
    var color: Color
    @ViewBuilder var accessory: Accessory
    @ViewBuilder var content: Content

    init(_ title: String, symbol: String, color: Color,
         @ViewBuilder accessory: () -> Accessory = { EmptyView() },
         @ViewBuilder content: () -> Content) {
        self.title = title
        self.symbol = symbol
        self.color = color
        self.accessory = accessory()
        self.content = content()
    }

    var body: some View {
        VStack(alignment: .leading, spacing: 12) {
            HStack(spacing: 6) {
                Label(title, systemImage: symbol)
                    .font(.subheadline.weight(.semibold))
                    .foregroundStyle(color)
                    .labelStyle(.titleAndIcon)
                Spacer(minLength: 8)
                accessory
                    .font(.subheadline)
                    .foregroundStyle(.secondary)
            }
            content
        }
        .padding(16)
        .frame(maxWidth: .infinity, alignment: .leading)
        .background(.background, in: .rect(cornerRadius: 14))
        .shadow(color: .black.opacity(0.04), radius: 2, y: 1)
    }
}

/// Big rounded number with a small unit, as Health shows its values.
struct Metric: View {
    var value: String
    var unit: String = ""
    var size: CGFloat = 28

    var body: some View {
        HStack(alignment: .firstTextBaseline, spacing: 3) {
            Text(value)
                .font(.system(size: size, weight: .semibold, design: .rounded))
                .monospacedDigit()
                .contentTransition(.numericText())
            if !unit.isEmpty {
                Text(unit)
                    .font(.system(size: size * 0.55, weight: .semibold, design: .rounded))
                    .foregroundStyle(.secondary)
            }
        }
    }
}

/// Small highlight tile used in the run summary grid.
struct StatTile: View {
    var title: String
    var symbol: String
    var color: Color
    var value: String
    var unit: String = ""

    var body: some View {
        VStack(alignment: .leading, spacing: 6) {
            Label(title, systemImage: symbol)
                .font(.caption.weight(.semibold))
                .foregroundStyle(color)
            Metric(value: value, unit: unit, size: 24)
        }
        .padding(14)
        .frame(maxWidth: .infinity, alignment: .leading)
        .background(.background, in: .rect(cornerRadius: 14))
        .shadow(color: .black.opacity(0.04), radius: 2, y: 1)
    }
}

/// Coloured dot with a label, for chart legends.
struct LegendItem: View {
    var color: Color
    var label: String
    var dashed = false

    var body: some View {
        HStack(spacing: 5) {
            if dashed {
                Capsule().stroke(color, style: StrokeStyle(lineWidth: 1.5, dash: [3, 2])).frame(width: 14, height: 2)
            } else {
                Circle().fill(color).frame(width: 8, height: 8)
            }
            Text(label)
        }
        .font(.caption)
        .foregroundStyle(.secondary)
    }
}

/// Horizontal gradient bar explaining the edge angle colours.
struct EdgeScaleLegend: View {
    var body: some View {
        VStack(spacing: 3) {
            Capsule()
                .fill(LinearGradient(gradient: Theme.edgeGradient, startPoint: .leading, endPoint: .trailing))
                .frame(height: 6)
            HStack {
                Text("0°")
                Spacer()
                Text("Edge Angle")
                Spacer()
                Text(Theme.edgeScaleMax.degrees)
            }
            .font(.caption2)
            .foregroundStyle(.secondary)
        }
        .frame(maxWidth: 220)
    }
}
