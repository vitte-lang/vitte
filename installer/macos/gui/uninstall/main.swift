// SPDX-License-Identifier: GPL-3.0-only AND LicenseRef-VFPL-1.0
// VITTEFOUNDATION PUBLIC LICENSE
// Version 1.0 — 2026
// Copyright (C) 2026 VitteFoundation
// https://vitte-lang.org/

import AppKit
import Foundation

struct VitteInstallation {
    let prefix: String
    let version: String
    let files: Int
}

final class UninstallerWindow: NSObject, NSApplicationDelegate, NSComboBoxDelegate {
    private var window: NSWindow!
    private var location: NSComboBox!
    private var details: NSTextField!
    private var output: NSTextView!
    private var progress: NSProgressIndicator!
    private var removeButton: NSButton!
    private var personalData: NSButton!
    private var installations: [VitteInstallation] = []

    func applicationDidFinishLaunching(_ notification: Notification) {
        buildWindow()
        refreshInstallations()
        window.center()
        window.makeKeyAndOrderFront(nil)
        NSApp.activate(ignoringOtherApps: true)
    }

    private func buildWindow() {
        let frame = NSRect(x: 0, y: 0, width: 720, height: 520)
        window = NSWindow(contentRect: frame, styleMask: [.titled, .closable, .miniaturizable], backing: .buffered, defer: false)
        window.title = "Uninstall Vitte"
        window.minSize = NSSize(width: 640, height: 480)
        let content = NSView(frame: frame)
        window.contentView = content

        let logo = NSImageView(frame: NSRect(x: 28, y: 425, width: 68, height: 68))
        if let logoURL = Bundle.main.url(forResource: "vitte-logo", withExtension: "png") { logo.image = NSImage(contentsOf: logoURL) }
        logo.imageScaling = .scaleProportionallyUpOrDown
        content.addSubview(logo)

        let heading = NSTextField(labelWithString: "Uninstall Vitte")
        heading.font = .systemFont(ofSize: 24, weight: .semibold)
        heading.frame = NSRect(x: 112, y: 460, width: 500, height: 32)
        content.addSubview(heading)
        let subtitle = NSTextField(wrappingLabelWithString: "Review detected Vitte installations. Only unchanged files recorded by the installation manifest are removed.")
        subtitle.font = .preferredFont(forTextStyle: .body)
        subtitle.frame = NSRect(x: 112, y: 421, width: 560, height: 40)
        content.addSubview(subtitle)

        let locationLabel = NSTextField(labelWithString: "Installation")
        locationLabel.frame = NSRect(x: 30, y: 382, width: 110, height: 22)
        content.addSubview(locationLabel)
        location = NSComboBox(frame: NSRect(x: 145, y: 378, width: 525, height: 28))
        location.isEditable = true
        location.usesDataSource = false
        location.delegate = self
        location.placeholderString = "Enter a Vitte install prefix"
        content.addSubview(location)

        details = NSTextField(wrappingLabelWithString: "")
        details.frame = NSRect(x: 30, y: 322, width: 640, height: 48)
        details.textColor = .secondaryLabelColor
        content.addSubview(details)

        personalData = NSButton(checkboxWithTitle: "Also remove this user's ~/.config/vitte and ~/.local/state/vitte data", target: nil, action: nil)
        personalData.frame = NSRect(x: 30, y: 287, width: 640, height: 22)
        personalData.state = .off
        content.addSubview(personalData)

        let scroll = NSScrollView(frame: NSRect(x: 30, y: 88, width: 640, height: 184))
        scroll.hasVerticalScroller = true
        scroll.borderType = .bezelBorder
        output = NSTextView(frame: scroll.bounds)
        output.isEditable = false
        output.drawsBackground = false
        output.font = .monospacedSystemFont(ofSize: 12, weight: .regular)
        output.textColor = .textColor
        output.string = "Manifest checks will be shown here."
        scroll.documentView = output
        content.addSubview(scroll)

        progress = NSProgressIndicator(frame: NSRect(x: 30, y: 54, width: 640, height: 18))
        progress.style = .bar
        progress.isIndeterminate = true
        progress.isHidden = true
        content.addSubview(progress)

        let refresh = NSButton(title: "Refresh", target: self, action: #selector(refreshClicked))
        refresh.frame = NSRect(x: 30, y: 16, width: 90, height: 30)
        refresh.keyEquivalent = "r"
        content.addSubview(refresh)
        removeButton = NSButton(title: "Uninstall…", target: self, action: #selector(uninstallClicked))
        removeButton.frame = NSRect(x: 544, y: 16, width: 126, height: 30)
        removeButton.bezelStyle = .rounded
        removeButton.keyEquivalent = "\r"
        content.addSubview(removeButton)
        updateSelection()
    }

    private func manifest(at prefix: String) -> VitteInstallation? {
        guard prefix.hasPrefix("/"), prefix != "/", !prefix.split(separator: "/").contains("..") else { return nil }
        let fm = FileManager.default
        let root = URL(fileURLWithPath: prefix).standardizedFileURL
        var current = URL(fileURLWithPath: "/")
        for component in root.pathComponents.dropFirst() {
            current.appendPathComponent(component)
            if let attrs = try? fm.attributesOfItem(atPath: current.path), attrs[.type] as? FileAttributeType == .typeSymbolicLink { return nil }
        }
        let path = root.appendingPathComponent("share/vitte/install-manifest.json")
        guard let data = try? Data(contentsOf: path),
              let object = try? JSONSerialization.jsonObject(with: data) as? [String: Any],
              object["product"] as? String == "Vitte",
              let version = object["version"] as? String,
              let files = object["files"] as? [[String: Any]] else { return nil }
        return VitteInstallation(prefix: root.path, version: version, files: files.count)
    }

    private func refreshInstallations() {
        let home = FileManager.default.homeDirectoryForCurrentUser.path
        let candidates = ["\(home)/.local", "/usr/local", "/opt/vitte", "\(home)/Applications/Vitte"]
        installations = candidates.compactMap { manifest(at: $0) }
        let selected = location.stringValue
        location.removeAllItems()
        location.addItems(withObjectValues: installations.map { $0.prefix })
        if installations.contains(where: { $0.prefix == selected }) { location.stringValue = selected }
        else if let first = installations.first { location.stringValue = first.prefix }
        updateSelection()
    }

    private func updateSelection() {
        let prefix = location.stringValue.trimmingCharacters(in: .whitespacesAndNewlines)
        if let item = manifest(at: prefix) {
            details.stringValue = "Vitte \(item.version) · \(item.files) manifest-listed files · \(item.prefix)"
            output.string = "Found a Vitte installation manifest.\nThe uninstaller will verify each SHA-256 checksum before deleting a file.\nModified files, symlinks, and files outside the selected prefix are preserved."
            removeButton.isEnabled = true
        } else {
            details.stringValue = "No valid Vitte manifest was found at this prefix."
            output.string = "Enter a prefix containing share/vitte/install-manifest.json.\nNo file changes are made until a valid manifest is found and you confirm removal."
            removeButton.isEnabled = false
        }
    }

    func comboBoxSelectionDidChange(_ notification: Notification) { updateSelection() }
    func controlTextDidChange(_ notification: Notification) { updateSelection() }
    @objc private func refreshClicked() { refreshInstallations() }

    @objc private func uninstallClicked() {
        let prefix = location.stringValue.trimmingCharacters(in: .whitespacesAndNewlines)
        guard let item = manifest(at: prefix) else { updateSelection(); return }
        let alert = NSAlert()
        alert.alertStyle = .critical
        alert.messageText = "Remove Vitte \(item.version)?"
        alert.informativeText = "Remove unchanged, manifest-owned files from:\n\(item.prefix)\n\nModified files, user projects, shared dependencies and unrelated editor settings will be preserved."
        alert.addButton(withTitle: "Uninstall Vitte")
        alert.addButton(withTitle: "Cancel")
        guard alert.runModal() == .alertFirstButtonReturn else { return }

        removeButton.isEnabled = false
        progress.isHidden = false
        progress.startAnimation(nil)
        output.string = "Removing manifest-owned files…\n"
        let userPrefix = FileManager.default.homeDirectoryForCurrentUser.path + "/.local"
        let removeUserState = personalData.state == .on && item.prefix == userPrefix
        DispatchQueue.global(qos: .userInitiated).async {
            let result = self.performUninstall(prefix: item.prefix, removeUserState: removeUserState)
            DispatchQueue.main.async {
                self.progress.stopAnimation(nil)
                self.progress.isHidden = true
                self.output.string = result.output
                self.removeButton.isEnabled = true
                let resultAlert = NSAlert()
                resultAlert.messageText = result.success ? "Vitte removal finished" : "Vitte removal needs attention"
                resultAlert.informativeText = result.success ? "The selected installation was processed. Review the report for files preserved for safety." : "The uninstaller returned an error. Review the details below; no success is claimed."
                resultAlert.alertStyle = result.success ? .informational : .warning
                resultAlert.addButton(withTitle: "OK")
                resultAlert.runModal()
                if result.success { self.refreshInstallations() }
            }
        }
    }

    private func performUninstall(prefix: String, removeUserState: Bool) -> (success: Bool, output: String) {
        let script = URL(fileURLWithPath: prefix).appendingPathComponent("share/vitte/installer/macos/uninstall.sh").path
        guard FileManager.default.isExecutableFile(atPath: script) else { return (false, "The installed macOS uninstaller is missing:\n\(script)") }
        var args = ["--prefix", prefix, "--yes"]
        if removeUserState { args.append("--complete") }
        let admin = prefix == "/usr/local" || prefix.hasPrefix("/opt/")
        if admin {
            let shellCommand = (["/bin/bash", script] + args).map(Self.shellQuote).joined(separator: " ")
            let appleScriptCommand = shellCommand.replacingOccurrences(of: "\\", with: "\\\\").replacingOccurrences(of: "\"", with: "\\\"").replacingOccurrences(of: "\n", with: "\\n")
            let source = "do shell script \"\(appleScriptCommand)\" with administrator privileges"
            var error: NSDictionary?
            let result = NSAppleScript(source: source)?.executeAndReturnError(&error)
            if let error = error { return (false, "Administrator authorization or uninstall failed:\n\(error)\n\nNo success was reported.") }
            return (true, result?.stringValue ?? "Vitte uninstall command completed.")
        }
        let process = Process()
        process.executableURL = URL(fileURLWithPath: "/bin/bash")
        process.arguments = [script] + args
        let pipe = Pipe()
        process.standardOutput = pipe
        process.standardError = pipe
        do {
            try process.run()
            let data = pipe.fileHandleForReading.readDataToEndOfFile()
            process.waitUntilExit()
            let output = String(data: data, encoding: .utf8) ?? "(uninstaller output was not UTF-8)"
            return (process.terminationStatus == 0, output)
        } catch { return (false, "Could not start the Vitte uninstaller:\n\(error)") }
    }

    private static func shellQuote(_ value: String) -> String {
        return "'" + value.replacingOccurrences(of: "'", with: "'\\''") + "'"
    }
}

let application = NSApplication.shared
let delegate = UninstallerWindow()
application.setActivationPolicy(.regular)
application.delegate = delegate
application.run()
