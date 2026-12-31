import AppKit
import InputHopCore
import ServiceManagement

final class AppDelegate: NSObject, NSApplicationDelegate {
    private enum Key { static let code = "code", address = "address", speed = "speed", ctrl = "ctrlAsCommand", running = "running" }

    private let defaults = UserDefaults.standard
    private let statusItem = NSStatusBar.system.statusItem(withLength: NSStatusItem.squareLength)
    private let menuStatus = NSMenuItem(title: "", action: nil, keyEquivalent: "")
    private let menuToggle = NSMenuItem(title: "Start", action: #selector(toggle), keyEquivalent: "")

    private var window: NSWindow!
    private let codeField = NSTextField()
    private let addressField = NSTextField()
    private let speedField = NSTextField()
    private let ctrlBox = NSButton(checkboxWithTitle: "Use Ctrl as Command (Ctrl+C copies)", target: nil, action: nil)
    private let loginBox = NSButton(checkboxWithTitle: "Start at login", target: nil, action: nil)
    private let startButton = NSButton(title: "Start", target: nil, action: nil)
    private let statusLabel = NSTextField(wrappingLabelWithString: "")
    private let pingLabel = NSTextField(labelWithString: "")

    private var running = false
    private var client: Client?
    private var activity: NSObjectProtocol?
    private var timer: Timer?
    private var connected = false

    func applicationDidFinishLaunching(_: Notification) {
        buildMainMenu()
        buildStatusItem()
        buildWindow()
        show("Stopped.")
        if defaults.bool(forKey: Key.running) { start(interactive: false) } else { showWindow() }
    }

    func applicationWillTerminate(_: Notification) {
        let last = client
        halt()
        last?.waitUntilFinished(seconds: 1)
    }

    func applicationShouldHandleReopen(_: NSApplication, hasVisibleWindows _: Bool) -> Bool {
        showWindow()
        return false
    }

    // MARK: Window

    /// Without this menu Cmd+V does not work in the text fields.
    private func buildMainMenu() {
        let edit = NSMenu(title: "Edit")
        edit.addItem(withTitle: "Cut", action: #selector(NSText.cut(_:)), keyEquivalent: "x")
        edit.addItem(withTitle: "Copy", action: #selector(NSText.copy(_:)), keyEquivalent: "c")
        edit.addItem(withTitle: "Paste", action: #selector(NSText.paste(_:)), keyEquivalent: "v")
        edit.addItem(withTitle: "Select All", action: #selector(NSText.selectAll(_:)), keyEquivalent: "a")
        edit.addItem(withTitle: "Close", action: #selector(NSWindow.performClose(_:)), keyEquivalent: "w")
        let item = NSMenuItem()
        item.submenu = edit
        let main = NSMenu()
        main.addItem(NSMenuItem())
        main.addItem(item)
        NSApp.mainMenu = main
    }

    private func buildStatusItem() {
        let image = NSImage(systemSymbolName: "cursorarrow.motionlines", accessibilityDescription: "InputHop")
        image?.isTemplate = true
        statusItem.button?.image = image
        let menu = NSMenu()
        menuToggle.target = self
        let open = NSMenuItem(title: "Open InputHop", action: #selector(showWindow), keyEquivalent: "")
        open.target = self
        menu.items = [menuStatus, .separator(), open, menuToggle, .separator(),
                      NSMenuItem(title: "Quit", action: #selector(NSApplication.terminate(_:)), keyEquivalent: "q")]
        statusItem.menu = menu
    }

    private func buildWindow() {
        codeField.stringValue = defaults.string(forKey: Key.code) ?? ""
        codeField.placeholderString = "ABCD-EFGH-JKLM-NP"
        addressField.stringValue = defaults.string(forKey: Key.address) ?? ""
        addressField.placeholderString = "192.168.1.10"
        speedField.stringValue = String(defaults.object(forKey: Key.speed) as? Int ?? 100)
        ctrlBox.state = defaults.bool(forKey: Key.ctrl) ? .on : .off
        loginBox.state = SMAppService.mainApp.status == .enabled ? .on : .off
        loginBox.target = self
        loginBox.action = #selector(toggleLogin)
        startButton.target = self
        startButton.action = #selector(toggle)
        startButton.bezelStyle = .rounded
        startButton.keyEquivalent = "\r"
        pingLabel.textColor = .secondaryLabelColor
        statusLabel.preferredMaxLayoutWidth = 340

        let hint = NSTextField(wrappingLabelWithString:
            "Ctrl+Alt+Home on the computer with the mouse switches it manually. Closing the window leaves InputHop in the menu bar.")
        hint.font = .systemFont(ofSize: NSFont.smallSystemFontSize)
        hint.textColor = .secondaryLabelColor
        hint.preferredMaxLayoutWidth = 340

        let speedRow = NSStackView(views: [NSTextField(labelWithString: "Cursor speed, %:"), speedField])
        let stack = NSStackView(views: [
            NSTextField(labelWithString: "Pairing code from the computer with the mouse:"), codeField,
            NSTextField(labelWithString: "Address of the computer with the mouse:"), addressField,
            speedRow, ctrlBox, loginBox, startButton, statusLabel, pingLabel, hint,
        ])
        stack.orientation = .vertical
        stack.alignment = .leading
        stack.spacing = 10
        stack.edgeInsets = NSEdgeInsets(top: 20, left: 20, bottom: 20, right: 20)
        stack.translatesAutoresizingMaskIntoConstraints = false
        NSLayoutConstraint.activate([
            codeField.widthAnchor.constraint(equalToConstant: 340),
            addressField.widthAnchor.constraint(equalToConstant: 340),
            speedField.widthAnchor.constraint(equalToConstant: 60),
            stack.widthAnchor.constraint(equalToConstant: 380),
        ])

        window = NSWindow(contentRect: .zero, styleMask: [.titled, .closable, .miniaturizable], backing: .buffered, defer: false)
        window.title = "InputHop"
        window.isReleasedWhenClosed = false
        window.contentView = stack
        window.setContentSize(stack.fittingSize)
        window.center()
    }

    @objc private func showWindow() {
        NSApp.activate(ignoringOtherApps: true)
        window.makeKeyAndOrderFront(nil)
    }

    private func show(_ status: String) {
        statusLabel.stringValue = status
        menuStatus.title = status
        statusItem.button?.toolTip = "InputHop: " + status
        window.setContentSize(window.contentView!.fittingSize)
    }

    private func updateControls() {
        for control in [codeField, addressField, speedField, ctrlBox] as [NSControl] { control.isEnabled = !running }
        startButton.title = running ? "Stop" : "Start"
        menuToggle.title = startButton.title
        statusItem.button?.appearsDisabled = !running
    }

    @objc private func toggleLogin() {
        do {
            if loginBox.state == .on { try SMAppService.mainApp.register() } else { try SMAppService.mainApp.unregister() }
        } catch {
            NSAlert(error: error).runModal()
        }
        loginBox.state = SMAppService.mainApp.status == .enabled ? .on : .off
    }

    // MARK: Connection

    @objc private func toggle() {
        if running {
            halt()
            defaults.set(false, forKey: Key.running)
            show("Stopped.")
        } else {
            start(interactive: true)
        }
    }

    private func start(interactive: Bool) {
        let code = codeField.stringValue
        let address = addressField.stringValue.trimmingCharacters(in: .whitespacesAndNewlines)
        guard Pairing.normalize(code) != nil else {
            return refuse("Enter the pairing code from the computer with the mouse: 14 letters and digits. "
                + "If the code there is shorter, update InputHop on that computer.", codeField)
        }
        guard !address.isEmpty else { return refuse("Enter the address of the computer with the mouse.", addressField) }
        let speed = min(max(Int(speedField.stringValue) ?? 100, 10), 500)
        speedField.stringValue = String(speed)

        defaults.set(code, forKey: Key.code)
        defaults.set(address, forKey: Key.address)
        defaults.set(speed, forKey: Key.speed)
        defaults.set(ctrlBox.state == .on, forKey: Key.ctrl)
        defaults.set(true, forKey: Key.running)

        running = true
        updateControls()
        // Otherwise macOS slows a background program down, and the cursor stutters.
        activity = ProcessInfo.processInfo.beginActivity(options: [.userInitiatedAllowingIdleSystemSleep, .latencyCritical],
                                                         reason: "Replaying the mouse and keyboard")
        let settings = ClientSettings(code: code, address: address, speedPercent: speed, ctrlAsCommand: ctrlBox.state == .on)

        // Without the permission the cursor would leave the first computer and get stuck here.
        let prompt = [kAXTrustedCheckOptionPrompt.takeUnretainedValue() as String: true] as CFDictionary
        if AXIsProcessTrustedWithOptions(prompt) { return connect(settings) }
        show("Allow InputHop in System Settings > Privacy & Security > Accessibility.")
        timer = Timer.scheduledTimer(withTimeInterval: 1, repeats: true) { [weak self] _ in
            if AXIsProcessTrusted() { self?.connect(settings) }
        }
    }

    private func refuse(_ text: String, _ field: NSTextField) {
        show(text)
        showWindow()
        window.makeFirstResponder(field)
    }

    private func connect(_ settings: ClientSettings) {
        timer?.invalidate()
        var current: Client?
        let client = Client(settings: settings, output: SystemOutput()) { status in
            DispatchQueue.main.async { [weak self] in
                // A stopped client may still report something.
                guard let self, let current, current === self.client else { return }
                self.connected = status == .connected
                self.pingLabel.stringValue = ""
                self.show(Self.text(status))
            }
        }
        current = client
        self.client = client
        client.start()
        timer = Timer.scheduledTimer(withTimeInterval: 1, repeats: true) { [weak self] _ in self?.showPing() }
    }

    private func halt() {
        client?.stop()
        client = nil
        timer?.invalidate()
        timer = nil
        if let activity { ProcessInfo.processInfo.endActivity(activity) }
        activity = nil
        running = false
        connected = false
        pingLabel.stringValue = ""
        updateControls()
    }

    private func showPing() {
        guard connected, let ping = client?.takePing() else { return }
        func ms(_ us: UInt32) -> String { String(format: "%.1f", Double(us) / 1000) }
        pingLabel.stringValue = ping.count == 0 ? "Ping: no reply in the last second"
            : "Ping: \(ms(ping.lastUs)) ms. Average \(ms(ping.averageUs)), maximum \(ms(ping.maxUs))"
    }

    private static func text(_ status: ClientStatus) -> String {
        switch status {
        case .connecting: return "Connecting..."
        case .connected: return "Connected."
        case .wrongVersion: return "Different InputHop versions. Install the same one on both computers."
        case .wrongCode: return "The codes on the two computers do not match."
        case .hostNotFound: return "No computer with this name. Try its IP address."
        case .unreachable:
            return "No connection. Check the address, the firewall on the other computer, and System Settings > Privacy & Security > Local Network."
        }
    }
}
