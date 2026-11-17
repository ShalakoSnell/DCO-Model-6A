// SPDX-License-Identifier: GPL-3.0-or-later
import AppKit
import SwiftUI

final class AppDelegate: NSObject, NSApplicationDelegate {
    func applicationDidFinishLaunching(_ notification: Notification) {
        // Needed when launched from Terminal (swift run) so the window comes to the front and gets keys.
        NSApp.setActivationPolicy(.regular)
        NSApp.activate(ignoringOtherApps: true)
    }

    func applicationShouldTerminateAfterLastWindowClosed(_ sender: NSApplication) -> Bool { true }
}

@main
struct DCOModel6AApp: App {
    @NSApplicationDelegateAdaptor(AppDelegate.self) private var appDelegate
    @StateObject private var model = SynthModel()

    var body: some Scene {
        WindowGroup("DCO Model 6A") {
            ContentView(model: model)
        }
        .windowResizability(.contentSize)
    }
}
