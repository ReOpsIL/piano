import Foundation

/// Text matching for the library search field.
///
/// Rules, chosen so that typing feels forgiving and predictable:
///  * case-, diacritic- and width-insensitive ("cafe" finds "Café");
///  * the query is split into words on whitespace and commas, and *every* word
///    must occur somewhere in the item (AND), in any order — so "warm jazz"
///    and "jazz warm" both narrow to the same presets;
///  * words match as substrings, so partial words work while still typing
///    ("harps" finds the harpsichords);
///  * an empty query matches everything.
enum LibrarySearch {
    /// Normalises text for comparison.
    static func fold(_ text: String) -> String {
        text.folding(options: [.caseInsensitive, .diacriticInsensitive, .widthInsensitive], locale: nil)
    }

    /// Splits a raw query into folded search words.
    static func words(in query: String) -> [String] {
        fold(query)
            .split(whereSeparator: { $0.isWhitespace || $0 == "," })
            .map(String.init)
    }

    /// True if every word occurs in the (already folded) search key.
    static func matches(_ searchKey: String, words: [String]) -> Bool {
        words.allSatisfy { searchKey.contains($0) }
    }
}
