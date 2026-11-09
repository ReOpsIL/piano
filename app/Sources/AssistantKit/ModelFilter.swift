import Foundation

/// How the model list in the assistant's settings is narrowed and ordered.
///
/// OpenRouter offers hundreds of models that can use tools. Most are of no interest to a player:
/// some are built for audio or video, some cost more than a chat about a patch is worth. This
/// narrows the list by words, vendor, input price and modality, and orders it by name or price.
public struct ModelFilter: Sendable, Equatable {
    /// Bands of input price, per million tokens. The input price is the one that counts here:
    /// every request carries the long catalogue of knobs and presets, and replies are short.
    public enum PriceRange: String, CaseIterable, Sendable, Identifiable {
        case any, free, underOne, oneToFive, fiveToTwenty, overTwenty

        public var id: String { rawValue }

        public var title: String {
            switch self {
            case .any: "Any price"
            case .free: "Free"
            case .underOne: "Under $1"
            case .oneToFive: "$1 to $5"
            case .fiveToTwenty: "$5 to $20"
            case .overTwenty: "Over $20"
            }
        }

        /// Whether a model is in this band. A model whose price is not known is only in `.any`.
        func contains(_ model: ModelInfo) -> Bool {
            if self == .any { return true }
            if self == .free { return model.isFree }
            guard let price = model.promptPricePerMillion else { return false }
            switch self {
            case .underOne: return price < 1
            case .oneToFive: return price >= 1 && price < 5
            case .fiveToTwenty: return price >= 5 && price < 20
            case .overTwenty: return price >= 20
            case .any, .free: return true
            }
        }
    }

    public enum Order: String, CaseIterable, Sendable, Identifiable {
        /// As the list came: Anthropic first, then by name.
        case name
        case cheapestFirst
        case dearestFirst

        public var id: String { rawValue }

        public var title: String {
            switch self {
            case .name: "By name"
            case .cheapestFirst: "Price: low to high"
            case .dearestFirst: "Price: high to low"
            }
        }
    }

    /// Words that must all appear in the model's name or id.
    public var words = ""
    /// Only models that read and write text (see `ModelInfo.isTextModel`).
    public var textOnly = true
    /// A `ModelInfo.vendorID`, or nil for every vendor.
    public var vendor: String?
    public var price = PriceRange.any
    public var order = Order.name

    public init() {}

    /// The models that pass, in order.
    public func apply(to models: [ModelInfo]) -> [ModelInfo] {
        let terms = words.lowercased().split(separator: " ")
        let passing = models.filter { model in
            if textOnly && !model.isTextModel { return false }
            if let vendor, model.vendorID != vendor { return false }
            if !price.contains(model) { return false }
            let text = (model.name + " " + model.id).lowercased()
            return terms.allSatisfy { text.contains($0) }
        }
        switch order {
        case .name:
            return passing
        case .cheapestFirst, .dearestFirst:
            // Models of unknown price go last either way; ties go by output price, then as listed.
            let cheapest = order == .cheapestFirst
            return passing.enumerated().sorted { a, b in
                let (pa, pb) = (a.element.promptPricePerMillion, b.element.promptPricePerMillion)
                if (pa == nil) != (pb == nil) { return pa != nil }
                if let pa, let pb, pa != pb { return cheapest ? pa < pb : pa > pb }
                let (oa, ob) = (a.element.completionPrice ?? 0, b.element.completionPrice ?? 0)
                if oa != ob { return cheapest ? oa < ob : oa > ob }
                return a.offset < b.offset
            }.map(\.element)
        }
    }

    /// The vendors among these models, by name, each with how many models it has.
    public static func vendors(in models: [ModelInfo]) -> [(id: String, name: String, count: Int)] {
        var found: [String: (name: String, count: Int)] = [:]
        for model in models {
            let entry = found[model.vendorID] ?? (model.vendorName, 0)
            found[model.vendorID] = (entry.name, entry.count + 1)
        }
        return found.map { (id: $0.key, name: $0.value.name, count: $0.value.count) }
            .sorted { $0.name.localizedCaseInsensitiveCompare($1.name) == .orderedAscending }
    }
}
