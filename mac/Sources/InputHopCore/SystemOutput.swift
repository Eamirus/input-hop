import AppKit
import Carbon
import IOKit.hidsystem
import IOKit.pwr_mgt

/// Sends artificial input to macOS. Needs the Accessibility permission, otherwise macOS silently drops the events.
/// Create it on the main thread, then use it from one thread.
public final class SystemOutput: InputOutput {
    private let source = CGEventSource(stateID: .hidSystemState)
    private let post: (CGEvent) -> Void
    /// On ISO keyboards macOS swaps the codes of the key under Esc and the key next to the left Shift.
    private let isoKeyboard = KBGetLayoutType(Int16(LMGetKbdType())) == OSType(kKeyboardISO)
    private var hidSystem: io_connect_t = 0
    private var capsLock = false
    private var activity: IOPMAssertionID = 0
    private var lastActivity = -Double.infinity

    public init(post: @escaping (CGEvent) -> Void = { $0.post(tap: .cghidEventTap) }) {
        self.post = post
        // Otherwise the trackpad would freeze for a moment after every artificial event.
        source?.localEventsSuppressionInterval = 0

        let service = IOServiceGetMatchingService(kIOMainPortDefault, IOServiceMatching(kIOHIDSystemClass))
        if service != 0 {
            IOServiceOpen(service, mach_task_self_, UInt32(kIOHIDParamConnectType), &hidSystem)
            IOObjectRelease(service)
        }
    }

    deinit { if hidSystem != 0 { IOServiceClose(hidSystem) } }

    public var displays: [CGRect] {
        var count: UInt32 = 0
        var ids = [CGDirectDisplayID](repeating: 0, count: 16)
        guard CGGetActiveDisplayList(16, &ids, &count) == .success else { return [] }
        return ids.prefix(Int(count)).map(CGDisplayBounds)
    }

    public var cursor: CGPoint { CGEvent(source: nil)?.location ?? .zero }
    public var doubleClickInterval: Double { NSEvent.doubleClickInterval }

    public func move(to: CGPoint, dx: Double, dy: Double, button: Int?, flags: CGEventFlags) {
        let type: CGEventType
        switch button {
        case nil: type = .mouseMoved
        case 0: type = .leftMouseDragged
        case 1: type = .rightMouseDragged
        default: type = .otherMouseDragged
        }
        let event = CGEvent(mouseEventSource: source, mouseType: type, mouseCursorPosition: to,
                            mouseButton: CGMouseButton(rawValue: UInt32(button ?? 0)) ?? .left)
        // Games and 3D editors read the movement, not the position.
        event?.setIntegerValueField(.mouseEventDeltaX, value: Int64(dx.rounded()))
        event?.setIntegerValueField(.mouseEventDeltaY, value: Int64(dy.rounded()))
        send(event, flags)
    }

    public func button(_ index: Int, down: Bool, at: CGPoint, clicks: Int, flags: CGEventFlags) {
        let type: CGEventType
        switch index {
        case 0: type = down ? .leftMouseDown : .leftMouseUp
        case 1: type = down ? .rightMouseDown : .rightMouseUp
        default: type = down ? .otherMouseDown : .otherMouseUp
        }
        let event = CGEvent(mouseEventSource: source, mouseType: type, mouseCursorPosition: at,
                            mouseButton: CGMouseButton(rawValue: UInt32(index)) ?? .left)
        event?.setIntegerValueField(.mouseEventButtonNumber, value: Int64(index))
        event?.setIntegerValueField(.mouseEventClickState, value: Int64(clicks))
        send(event, flags)
    }

    public func scroll(up: Int32, right: Int32, flags: CGEventFlags) {
        send(CGEvent(scrollWheelEvent2Source: source, units: .line, wheelCount: 2, wheel1: up, wheel2: -right, wheel3: 0), flags)
    }

    public func key(_ code: CGKeyCode, down: Bool, isRepeat: Bool, flags: CGEventFlags) {
        let event = CGEvent(keyboardEventSource: source, virtualKey: physicalCode(code), keyDown: down)
        event?.setIntegerValueField(.keyboardEventAutorepeat, value: isRepeat ? 1 : 0)
        send(event, flags)
    }

    public func modifier(_ code: CGKeyCode, flags: CGEventFlags) {
        let event = CGEvent(keyboardEventSource: source, virtualKey: code, keyDown: true)
        event?.type = .flagsChanged
        send(event, flags)
    }

    public func toggleCapsLock() {
        readCapsLock()
        IOHIDSetModifierLockState(hidSystem, Int32(kIOHIDCapsLockState), !capsLock)
    }

    public func media(_ key: MediaKey, down: Bool, isRepeat: Bool) {
        let state = down ? 0xA : 0xB
        let event = NSEvent.otherEvent(with: .systemDefined, location: .zero,
                                       modifierFlags: NSEvent.ModifierFlags(rawValue: UInt(state << 8)), timestamp: 0,
                                       windowNumber: 0, context: nil, subtype: 8,
                                       data1: key.rawValue << 16 | state << 8 | (isRepeat ? 1 : 0), data2: -1)
        keepAwake()
        if let event = event?.cgEvent { post(event) }
    }

    private func physicalCode(_ code: CGKeyCode) -> CGKeyCode {
        guard isoKeyboard else { return code }
        return code == 0x32 ? 0x0A : code == 0x0A ? 0x32 : code
    }

    private func readCapsLock() {
        IOHIDGetModifierLockState(hidSystem, Int32(kIOHIDCapsLockState), &capsLock)
    }

    private func send(_ event: CGEvent?, _ flags: CGEventFlags) {
        guard let event else { return }
        keepAwake()
        if event.type == .keyDown || event.type == .keyUp || event.type == .flagsChanged { readCapsLock() }
        event.flags = capsLock ? flags.union(.maskAlphaShift) : flags
        post(event)
    }

    /// Artificial events do not wake the display.
    private func keepAwake() {
        let now = ProcessInfo.processInfo.systemUptime
        guard now - lastActivity > 5 else { return }
        lastActivity = now
        IOPMAssertionDeclareUserActivity("InputHop" as CFString, kIOPMUserActiveLocal, &activity)
    }
}
