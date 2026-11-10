import AppKit
import Arranger
import AssistantKit
import Foundation
import ImageIO
import PDFKit
import UniformTypeIdentifiers

/// A file or picture given to the assistant with a message.
///
/// - Pictures (a photo or screenshot of a score, a chord chart) go to the model as images, made
///   no larger than the model can use.
/// - A PDF goes as its text, if it has any, and its first pages as pictures, because printed
///   music has no text to read.
/// - Text (chord charts, lyrics with chords, ABC, tab) goes as text.
/// - MusicXML and MIDI files are read here, exactly, and become the take; the model gets their
///   notes as note text. That is the reliable way in: reading notes off a picture is not.
struct AssistantAttachment: Identifiable, Equatable {
    enum Kind: String, Equatable {
        case image, pdf, text, score, midi
    }

    let id = UUID()
    var name: String
    var kind: Kind
    var images: [ImageData] = []
    var text: String?
    /// A MusicXML or MIDI file, read.
    var arrangement: Arrangement?
    var thumbnail: NSImage?
    /// Said with it to the player and the model: "8 of 20 pages".
    var note: String?

    static func == (a: AssistantAttachment, b: AssistantAttachment) -> Bool { a.id == b.id }

    /// The longest side of a picture sent. Larger ones are scaled down by the model's provider
    /// anyway, at the same cost; smaller ones are sent as they are.
    static let maxPixels = 1568
    static let maxPages = 8
    static let maxText = 60_000

    var symbol: String {
        switch kind {
        case .image: "photo"
        case .pdf: "doc.richtext"
        case .text: "doc.text"
        case .score: "music.note.list"
        case .midi: "pianokeys"
        }
    }

    /// What the chip says under the name.
    var detail: String {
        if let note { return note }
        switch kind {
        case .image: return "picture"
        case .pdf: return "PDF"
        case .text: return "text"
        case .score, .midi:
            guard let arrangement else { return "music" }
            return "\(arrangement.tracks.count) track\(arrangement.tracks.count == 1 ? "" : "s"), \(arrangement.barCount) bars"
        }
    }

    struct Problem: Error, LocalizedError {
        let message: String
        var errorDescription: String? { message }
    }

    // MARK: Reading

    static let readableTypes: [UTType] = [
        .image, .pdf, .plainText, .text, .midi, .xml,
        UTType(filenameExtension: "musicxml") ?? .xml, UTType(filenameExtension: "mxl") ?? .data,
        UTType(filenameExtension: "abc") ?? .plainText,
    ]

    /// Reads a file dropped or chosen.
    static func load(_ url: URL) throws -> AssistantAttachment {
        let name = url.lastPathComponent
        let ext = url.pathExtension.lowercased()
        let type = UTType(filenameExtension: ext)
        if ext == "mid" || ext == "midi" || type?.conforms(to: .midi) == true {
            let data = try Data(contentsOf: url)
            guard let arrangement = EngineController.arrangement(fromMidi: data, name: url.deletingPathExtension().lastPathComponent) else {
                throw Problem(message: "\(name) has no notes the app can read.")
            }
            return AssistantAttachment(name: name, kind: .midi, arrangement: arrangement)
        }
        if ext == "musicxml" || ext == "mxl" || (ext == "xml" && isMusicXML(url)) {
            let data = ext == "mxl" ? try unzipMusicXML(url) : try Data(contentsOf: url)
            do {
                var arrangement = try MusicXMLReader.read(data, title: url.deletingPathExtension().lastPathComponent)
                arrangement.source = name
                return AssistantAttachment(name: name, kind: .score, arrangement: arrangement)
            } catch let problem as MusicXMLReader.Problem {
                throw Problem(message: "\(name): \(problem.message)")
            }
        }
        if ext == "pdf" || type?.conforms(to: .pdf) == true { return try loadPDF(url) }
        if type?.conforms(to: .image) == true {
            guard let source = CGImageSourceCreateWithURL(url as CFURL, nil), let image = scaled(source) else {
                throw Problem(message: "\(name) is not a picture the app can read.")
            }
            return try picture(image, name: name)
        }
        // Anything else is tried as text.
        let data = try Data(contentsOf: url)
        guard let text = String(data: data, encoding: .utf8) ?? String(data: data, encoding: .isoLatin1),
              !text.contains("\0") else {
            throw Problem(message: "\(name) is neither text, a picture, a PDF, MusicXML nor MIDI.")
        }
        var attachment = AssistantAttachment(name: name, kind: .text, text: String(text.prefix(maxText)))
        if text.count > maxText { attachment.note = "the first \(maxText / 1000)k characters" }
        return attachment
    }

    /// A picture pasted or dragged in without a file (a screenshot on the clipboard).
    static func load(image: NSImage, name: String = "Pasted picture") throws -> AssistantAttachment {
        guard let tiff = image.tiffRepresentation, let source = CGImageSourceCreateWithData(tiff as CFData, nil),
              let scaled = scaled(source) else {
            throw Problem(message: "The picture could not be read.")
        }
        return try picture(scaled, name: name)
    }

    private static func picture(_ image: CGImage, name: String) throws -> AssistantAttachment {
        guard let data = encoded(image) else { throw Problem(message: "The picture could not be prepared.") }
        return AssistantAttachment(name: name, kind: .image, images: [data],
                                   thumbnail: NSImage(cgImage: image, size: NSSize(width: image.width, height: image.height)))
    }

    /// Scaled so its longest side is at most `maxPixels`, turned the right way up.
    private static func scaled(_ source: CGImageSource) -> CGImage? {
        let options: [CFString: Any] = [
            kCGImageSourceCreateThumbnailFromImageAlways: true,
            kCGImageSourceCreateThumbnailWithTransform: true,
            kCGImageSourceThumbnailMaxPixelSize: maxPixels,
        ]
        return CGImageSourceCreateThumbnailAtIndex(source, 0, options as CFDictionary)
    }

    /// PNG keeps the thin lines of printed music sharp; a large photo goes as JPEG instead.
    private static func encoded(_ image: CGImage) -> ImageData? {
        func write(_ type: UTType, _ properties: [CFString: Any] = [:]) -> Data? {
            let data = NSMutableData()
            guard let destination = CGImageDestinationCreateWithData(data, type.identifier as CFString, 1, nil) else { return nil }
            CGImageDestinationAddImage(destination, image, properties as CFDictionary)
            return CGImageDestinationFinalize(destination) ? data as Data : nil
        }
        if let png = write(.png), png.count < 1_500_000 { return ImageData(bytes: png, mediaType: "image/png") }
        guard let jpeg = write(.jpeg, [kCGImageDestinationLossyCompressionQuality: 0.88]) else { return nil }
        return ImageData(bytes: jpeg, mediaType: "image/jpeg")
    }

    private static func loadPDF(_ url: URL) throws -> AssistantAttachment {
        guard let document = PDFDocument(url: url) else { throw Problem(message: "\(url.lastPathComponent) could not be opened.") }
        var attachment = AssistantAttachment(name: url.lastPathComponent, kind: .pdf)
        let text = (document.string ?? "").trimmingCharacters(in: .whitespacesAndNewlines)
        if !text.isEmpty { attachment.text = String(text.prefix(maxText)) }
        let pages = min(document.pageCount, maxPages)
        for index in 0..<pages {
            guard let page = document.page(at: index) else { continue }
            let bounds = page.bounds(for: .mediaBox)
            let scale = Double(maxPixels) / max(bounds.width, bounds.height)
            let size = NSSize(width: bounds.width * scale, height: bounds.height * scale)
            let thumbnail = page.thumbnail(of: size, for: .mediaBox)
            guard let image = thumbnail.cgImage(forProposedRect: nil, context: nil, hints: nil),
                  let data = encoded(image) else { continue }
            attachment.images.append(data)
            if index == 0 { attachment.thumbnail = thumbnail }
        }
        if attachment.images.isEmpty && attachment.text == nil {
            throw Problem(message: "\(url.lastPathComponent) has nothing the app can read.")
        }
        attachment.note = document.pageCount > pages
            ? "the first \(pages) of \(document.pageCount) pages"
            : "\(document.pageCount) page\(document.pageCount == 1 ? "" : "s")"
        return attachment
    }

    private static func isMusicXML(_ url: URL) -> Bool {
        guard let handle = try? FileHandle(forReadingFrom: url) else { return false }
        defer { try? handle.close() }
        let head = String(decoding: (try? handle.read(upToCount: 2048)) ?? Data(), as: UTF8.self)
        return head.contains("score-partwise") || head.contains("score-timewise")
    }

    /// A compressed MusicXML file (.mxl) is a zip with the score named in its container.
    private static func unzipMusicXML(_ url: URL) throws -> Data {
        func unzip(_ member: String) throws -> Data {
            let process = Process()
            process.executableURL = URL(fileURLWithPath: "/usr/bin/unzip")
            process.arguments = ["-p", url.path, member]
            let pipe = Pipe()
            process.standardOutput = pipe
            process.standardError = FileHandle.nullDevice
            try process.run()
            let data = pipe.fileHandleForReading.readDataToEndOfFile()
            process.waitUntilExit()
            guard process.terminationStatus == 0, !data.isEmpty else {
                throw Problem(message: "\(url.lastPathComponent) could not be unpacked.")
            }
            return data
        }
        let container = String(decoding: try unzip("META-INF/container.xml"), as: UTF8.self)
        guard let range = container.range(of: #"full-path="([^"]+)""#, options: .regularExpression) else {
            throw Problem(message: "\(url.lastPathComponent) does not say where its score is.")
        }
        let path = container[range].dropFirst("full-path=\"".count).dropLast()
        return try unzip(String(path))
    }

    // MARK: Sending

    /// What the model reads about this attachment, before any pictures.
    func description(for arrangementText: String?) -> String {
        var lines = ["Attached: \(name) (\(kind == .score ? "MusicXML" : kind.rawValue)\(note.map { ", \($0)" } ?? ""))."]
        switch kind {
        case .image:
            lines.append("The picture follows.")
        case .pdf:
            if let text { lines.append("Its text:\n\"\"\"\n\(text)\n\"\"\"") }
            if !images.isEmpty { lines.append("Its pages follow as pictures (\(images.count)).") }
        case .text:
            lines.append("\"\"\"\n\(text ?? "")\n\"\"\"")
        case .score, .midi:
            lines.append("It was read exactly and is now the current take (replacing any before).")
            if let arrangementText { lines.append(arrangementText) }
        }
        return lines.joined(separator: "\n")
    }
}
