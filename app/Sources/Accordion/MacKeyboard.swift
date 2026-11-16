/// The four letter rows of a Mac keyboard, by physical position.
///
/// Keys are named by their *virtual key code*, which is the key's place on the keyboard and not the
/// letter printed on it, so the accordion lands in the same place on AZERTY and QWERTZ keyboards.
/// The labels are the ANSI (US) letters, which is what most MacBooks print.
///
/// Each row lies a little to the right of the one above (about half a key from the number row to
/// QWERTY, a quarter to ASDF, half again to ZXCV), which is close to the half-button stagger of an
/// accordion's rows. So ten keys a row, from the left, make a fingerboard: the button under each key
/// is the one drawn there.
public enum MacKeyboard {
    /// One key: its virtual key code and the letter printed on it.
    public struct Key: Hashable, Sendable {
        public let code: UInt16
        public let label: String

        public init(code: UInt16, label: String) {
            self.code = code
            self.label = label
        }
    }

    /// Number row: 1 to 0.
    public static let numberRow = keys([
        (0x12, "1"), (0x13, "2"), (0x14, "3"), (0x15, "4"), (0x17, "5"),
        (0x16, "6"), (0x1A, "7"), (0x1C, "8"), (0x19, "9"), (0x1D, "0"),
    ])
    /// QWERTY row: Q to P.
    public static let topRow = keys([
        (0x0C, "Q"), (0x0D, "W"), (0x0E, "E"), (0x0F, "R"), (0x11, "T"),
        (0x10, "Y"), (0x20, "U"), (0x22, "I"), (0x1F, "O"), (0x23, "P"),
    ])
    /// Home row: A to ;.
    public static let homeRow = keys([
        (0x00, "A"), (0x01, "S"), (0x02, "D"), (0x03, "F"), (0x05, "G"),
        (0x04, "H"), (0x26, "J"), (0x28, "K"), (0x25, "L"), (0x29, ";"),
    ])
    /// Bottom row: Z to /.
    public static let bottomRow = keys([
        (0x06, "Z"), (0x07, "X"), (0x08, "C"), (0x09, "V"), (0x0B, "B"),
        (0x2D, "N"), (0x2E, "M"), (0x2B, ","), (0x2F, "."), (0x2C, "/"),
    ])

    /// The rows from the top: number, QWERTY, home, bottom.
    public static let rows = [numberRow, topRow, homeRow, bottomRow]

    /// Keys a row lends to the fingerboard.
    public static let columns = 10

    private static func keys(_ pairs: [(UInt16, String)]) -> [Key] {
        pairs.map { Key(code: $0.0, label: $0.1) }
    }
}
