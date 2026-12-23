import Foundation
import Observation

enum CameraMode: String, CaseIterable, Identifiable {
    case chase = "Chase", orbit = "Orbit", top = "Top"
    var id: Self { self }
}

/// Free camera angles, changed by dragging and pinching in orbit mode.
struct Orbit {
    var yaw = -90.0 * .pi / 180
    var pitch = 45.0 * .pi / 180
    var dist = 7.0
}

/// Playback state of the turn replay: the selected turn's dense kinematics, time, speed and camera.
@Observable
final class TurnPlayer {
    static let samples = 240

    var time = 0.0  // within the turn [s]
    var isPlaying = true
    var speed = 0.25
    var camera: CameraMode = .chase
    var orbit = Orbit()
    private(set) var kinematics = Kinematics()
    private(set) var duration = 1.0
    private(set) var turnIndex: Int?

    var phase: Double { (time / duration).clamped(0, 1) }
    var state: KinematicState { kinematics.at(phase) }

    /// Loads a turn; restarts playback when it differs from the current one.
    func load(_ index: Int, of analysis: Analysis) {
        guard index != turnIndex, analysis.turns.indices.contains(index) else { return }
        let turn = analysis.turns[index]
        kinematics = Analysis.kinematics(turn, headingSign: analysis.headingSign, samples: Self.samples)
        duration = turn.duration
        time = 0
        turnIndex = index
    }

    /// Advances by wall-clock time; loops the turn.
    func advance(by dt: Double) {
        guard isPlaying else { return }
        time += min(dt, 0.1) * speed
        if time > duration { time = 0 }
    }

    func scrub(to phase: Double) {
        time = phase.clamped(0, 1) * duration
        isPlaying = false
    }

    func nextCamera() {
        let all = CameraMode.allCases
        camera = all[(all.firstIndex(of: camera)! + 1) % all.count]
    }

    func drag(by delta: CGSize) {
        camera = .orbit  // dragging always means "let me look around"
        orbit.yaw -= delta.width * 0.008
        orbit.pitch = (orbit.pitch + delta.height * 0.006).clamped(0.08, 1.45)
    }

    func zoom(by factor: Double) {
        camera = .orbit
        orbit.dist = (orbit.dist / factor).clamped(2.5, 20)
    }
}
