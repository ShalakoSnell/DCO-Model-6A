// SPDX-License-Identifier: GPL-3.0-or-later
import SwiftUI

/// Five-octave playable keyboard. Click or drag across the keys; keys light up for
/// mouse and computer-keyboard notes.
struct KeyboardView: View {
    @ObservedObject var model: SynthModel

    let lowNote = 36   // C2
    let highNote = 96  // C7

    private let whiteWidth: CGFloat = 30
    private let whiteHeight: CGFloat = 140
    private let blackWidth: CGFloat = 18
    private let blackHeight: CGFloat = 88

    @State private var mouseNote: Int? = nil

    private struct Key: Identifiable {
        let id: Int      // MIDI note
        let x: CGFloat
    }

    private static func isBlack(_ note: Int) -> Bool { [1, 3, 6, 8, 10].contains(note % 12) }

    private var whiteKeys: [Key] {
        var keys: [Key] = []
        var index = 0
        for note in lowNote...highNote where !Self.isBlack(note) {
            keys.append(Key(id: note, x: CGFloat(index) * whiteWidth))
            index += 1
        }
        return keys
    }

    private var blackKeys: [Key] {
        var keys: [Key] = []
        var whitesSoFar = 0
        for note in lowNote...highNote {
            if Self.isBlack(note) {
                keys.append(Key(id: note, x: CGFloat(whitesSoFar) * whiteWidth - blackWidth / 2))
            } else {
                whitesSoFar += 1
            }
        }
        return keys
    }

    var body: some View {
        let whites = whiteKeys
        let blacks = blackKeys
        let width = CGFloat(whites.count) * whiteWidth
        let computerRange = (model.octave + 1) * 12...(model.octave + 1) * 12 + 17

        VStack(spacing: 0) {
            // brushed-metal key slip with a strip of red felt where the keys meet the case
            Rectangle()
                .fill(LinearGradient(colors: [Color(white: 0.62), Color(white: 0.48), Color(white: 0.36)],
                                     startPoint: .top, endPoint: .bottom))
                .frame(width: width, height: 10)
            Rectangle()
                .fill(Color(red: 0.45, green: 0.08, blue: 0.07))
                .frame(width: width, height: 3)
            keys(whites: whites, blacks: blacks, width: width, computerRange: computerRange)
        }
    }

    private func keys(whites: [Key], blacks: [Key], width: CGFloat, computerRange: ClosedRange<Int>) -> some View {
        ZStack(alignment: .topLeading) {
            ForEach(whites) { key in
                let down = model.pressedNotes.contains(key.id)
                ZStack(alignment: .bottom) {
                    RoundedRectangle(cornerRadius: 3)
                        .fill(LinearGradient(
                            colors: down
                                ? [Color(red: 0.98, green: 0.70, blue: 0.48), Color(red: 0.90, green: 0.58, blue: 0.38)]
                                : [Color(red: 0.97, green: 0.94, blue: 0.86), Color(red: 0.90, green: 0.86, blue: 0.76)],
                            startPoint: .top, endPoint: .bottom))
                    RoundedRectangle(cornerRadius: 3).stroke(Color.black.opacity(0.8), lineWidth: 1)
                    if key.id % 12 == 0 {
                        Text("C\(key.id / 12 - 1)")
                            .font(.system(size: 9))
                            .foregroundColor(Panel.ink.opacity(0.45))
                            .padding(.bottom, 6)
                    }
                    if computerRange.contains(key.id) {
                        Rectangle().fill(Panel.stripe.opacity(0.6)).frame(height: 3).padding(.bottom, 1)
                    }
                }
                .frame(width: whiteWidth, height: whiteHeight)
                .offset(x: key.x)
            }
            ForEach(blacks) { key in
                let down = model.pressedNotes.contains(key.id)
                RoundedRectangle(cornerRadius: 2)
                    .fill(LinearGradient(
                        colors: down
                            ? [Color(red: 0.85, green: 0.38, blue: 0.20), Color(red: 0.62, green: 0.25, blue: 0.12)]
                            : [Color(white: 0.20), Color(white: 0.05)],
                        startPoint: .top, endPoint: .bottom))
                    .overlay(RoundedRectangle(cornerRadius: 2).stroke(Color.black, lineWidth: 1))
                    .shadow(color: .black.opacity(0.5), radius: 1, x: 1, y: 2)
                    .frame(width: blackWidth, height: blackHeight)
                    .offset(x: key.x)
            }
        }
        .frame(width: width, height: whiteHeight, alignment: .topLeading)
        .contentShape(Rectangle())
        .gesture(
            DragGesture(minimumDistance: 0)
                .onChanged { g in
                    let note = noteAt(g.location, whites: whites, blacks: blacks)
                    if note != mouseNote {
                        if let old = mouseNote { model.noteUp(old) }
                        if let new = note { model.noteDown(new) }
                        mouseNote = note
                    }
                }
                .onEnded { _ in
                    if let old = mouseNote { model.noteUp(old) }
                    mouseNote = nil
                }
        )
    }

    private func noteAt(_ p: CGPoint, whites: [Key], blacks: [Key]) -> Int? {
        guard p.y >= 0, p.y <= whiteHeight else { return nil }
        if p.y <= blackHeight, let black = blacks.first(where: { p.x >= $0.x && p.x < $0.x + blackWidth }) {
            return black.id
        }
        let index = Int(floor(p.x / whiteWidth))
        guard index >= 0, index < whites.count else { return nil }
        return whites[index].id
    }
}
