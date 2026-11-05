import CoreGraphics

/// Geometry of the 88-key keyboard (A0...C8) for a given size: key rectangles
/// for drawing and hit-testing.
///
/// White keys are equal-width. Black keys are 58% of a white key wide and
/// 63% as long, and — as on a real piano — are *not* centred on the gap
/// between white keys: within each group the outer black keys are pushed
/// outwards (C# left, D# right; F# left, A# right, G# centred). That small
/// asymmetry is what makes a drawn keyboard read as "real" rather than as a
/// diagram.
struct KeyLayout {
    struct Key {
        let note: Int
        let isBlack: Bool
        let rect: CGRect
    }

    static let firstNote = 21
    static let lastNote = 108

    let whiteKeys: [Key]
    let blackKeys: [Key]
    let whiteWidth: CGFloat

    /// Pitch classes of the black keys.
    static func isBlack(_ note: Int) -> Bool {
        [1, 3, 6, 8, 10].contains(((note % 12) + 12) % 12)
    }

    /// Offset of a black key from the white-key boundary, in white-key widths.
    private static func blackOffset(pitchClass: Int) -> CGFloat {
        switch pitchClass {
        case 1: -0.10  // C#
        case 3: 0.10   // D#
        case 6: -0.13  // F#
        case 10: 0.13  // A#
        default: 0     // G#
        }
    }

    /// - Parameters:
    ///   - rect: The area holding the keys (excluding any key slip above them).
    init(in rect: CGRect) {
        let whiteCount = (Self.firstNote...Self.lastNote).filter { !Self.isBlack($0) }.count
        let whiteWidth = rect.width / CGFloat(whiteCount)
        let blackWidth = whiteWidth * 0.58
        let blackHeight = rect.height * 0.63

        var whites: [Key] = []
        var blacks: [Key] = []
        var whiteIndex = 0
        for note in Self.firstNote...Self.lastNote {
            if Self.isBlack(note) {
                // A black key sits on the boundary after the previous white key.
                let boundary = rect.minX + CGFloat(whiteIndex) * whiteWidth
                let center = boundary + Self.blackOffset(pitchClass: note % 12) * whiteWidth
                blacks.append(Key(note: note, isBlack: true,
                                  rect: CGRect(x: center - blackWidth / 2, y: rect.minY,
                                               width: blackWidth, height: blackHeight)))
            } else {
                whites.append(Key(note: note, isBlack: false,
                                  rect: CGRect(x: rect.minX + CGFloat(whiteIndex) * whiteWidth, y: rect.minY,
                                               width: whiteWidth, height: rect.height)))
                whiteIndex += 1
            }
        }
        self.whiteKeys = whites
        self.blackKeys = blacks
        self.whiteWidth = whiteWidth
    }

    /// The key under `point` (black keys win, as they sit on top) and the
    /// relative depth of the click along the key, 0 (back) ... 1 (front edge).
    func hit(_ point: CGPoint) -> (note: Int, depth: CGFloat)? {
        for key in blackKeys where key.rect.contains(point) {
            return (key.note, (point.y - key.rect.minY) / key.rect.height)
        }
        for key in whiteKeys where key.rect.contains(point) {
            return (key.note, (point.y - key.rect.minY) / key.rect.height)
        }
        return nil
    }

    /// Horizontal centre of a note's key (for glows on the key slip).
    func centerX(of note: Int) -> CGFloat? {
        let keys = Self.isBlack(note) ? blackKeys : whiteKeys
        return keys.first { $0.note == note }?.rect.midX
    }
}
