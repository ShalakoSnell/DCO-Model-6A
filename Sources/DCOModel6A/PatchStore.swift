// SPDX-License-Identifier: GPL-3.0-or-later
import AppKit
import Foundation
import UniformTypeIdentifiers

/// Saves and loads patches as small JSON files:
///   { "format": "dco6a-1", "name": "...", "params": { "VcfFreq": 0.42, ... } }
/// Parameters are stored by name, so patches keep working when new parameters are added later
/// (anything missing from a file simply keeps its default).
enum PatchStore {
    static let format = "dco6a-1"

    /// ~/Library/Application Support/DCO Model 6A/Patches
    static var folder: URL {
        let base = FileManager.default.urls(for: .applicationSupportDirectory, in: .userDomainMask).first
            ?? URL(fileURLWithPath: NSHomeDirectory())
        let dir = base.appendingPathComponent("DCO Model 6A/Patches", isDirectory: true)
        try? FileManager.default.createDirectory(at: dir, withIntermediateDirectories: true)
        return dir
    }

    struct Patch: Codable {
        var format: String
        var name: String
        var params: [String: Float]
    }

    static func save(name: String, params: [String: Float], to url: URL) throws {
        let patch = Patch(format: format, name: name, params: params)
        let encoder = JSONEncoder()
        encoder.outputFormatting = [.prettyPrinted, .sortedKeys]
        try encoder.encode(patch).write(to: url, options: .atomic)
    }

    static func load(from url: URL) throws -> Patch {
        try JSONDecoder().decode(Patch.self, from: Data(contentsOf: url))
    }

    /// Patch files in the patches folder, newest first.
    static func list() -> [URL] {
        let keys: [URLResourceKey] = [.contentModificationDateKey]
        let files = (try? FileManager.default.contentsOfDirectory(at: folder, includingPropertiesForKeys: keys)) ?? []
        return files.filter { $0.pathExtension.lowercased() == "json" }.sorted {
            let a = (try? $0.resourceValues(forKeys: Set(keys)).contentModificationDate) ?? .distantPast
            let b = (try? $1.resourceValues(forKeys: Set(keys)).contentModificationDate) ?? .distantPast
            return a > b
        }
    }

    /// Shows a save panel in the patches folder. Returns the chosen URL, or nil if cancelled.
    static func askWhereToSave(suggestedName: String) -> URL? {
        let panel = NSSavePanel()
        panel.title = "Save patch"
        panel.allowedContentTypes = [.json]
        panel.directoryURL = folder
        panel.nameFieldStringValue = suggestedName + ".json"
        return panel.runModal() == .OK ? panel.url : nil
    }

    /// Shows an open panel in the patches folder. Returns the chosen URL, or nil if cancelled.
    static func askWhichToLoad() -> URL? {
        let panel = NSOpenPanel()
        panel.title = "Load patch"
        panel.allowedContentTypes = [.json]
        panel.directoryURL = folder
        panel.allowsMultipleSelection = false
        return panel.runModal() == .OK ? panel.url : nil
    }
}
