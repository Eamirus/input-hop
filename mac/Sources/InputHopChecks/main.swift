// swift run InputHopChecks                 checks the logic without touching the real cursor
// swift run InputHopChecks connect <port>  connects to test/fake-host.mjs and prints what would be replayed
import CoreGraphics
import Foundation
import InputHopCore

final class Recorder: InputOutput {
    var displays = [CGRect(x: 0, y: 0, width: 1000, height: 800)]
    var cursor = CGPoint.zero
    var doubleClickInterval = 0.5
    var log: [String] = []
    var live = false

    private func add(_ line: String) {
        log.append(line)
        if live { print(line) }
    }

    func take() -> [String] {
        defer { log = [] }
        return log
    }

    func move(to: CGPoint, dx: Double, dy: Double, button: Int?, flags: CGEventFlags) {
        cursor = to
        add("move \(Int(to.x)),\(Int(to.y))" + (button.map { " drag \($0)" } ?? ""))
    }
    func button(_ index: Int, down: Bool, at: CGPoint, clicks: Int, flags: CGEventFlags) {
        add("button \(index) \(down ? "down" : "up") x\(clicks)")
    }
    func scroll(up: Int32, right: Int32, flags: CGEventFlags) { add("scroll \(up),\(right)") }
    func key(_ code: CGKeyCode, down: Bool, isRepeat: Bool, flags: CGEventFlags) {
        add("key \(code) \(down ? "down" : "up")\(isRepeat ? " repeat" : "")\(names(flags))")
    }
    func modifier(_ code: CGKeyCode, flags: CGEventFlags) { add("modifier \(code)\(names(flags))") }
    func toggleCapsLock() { add("caps") }
    func media(_ key: MediaKey, down: Bool, isRepeat: Bool) { add("media \(key) \(down ? "down" : "up")") }

    private func names(_ flags: CGEventFlags) -> String {
        let all: [(CGEventFlags, String)] = [(.maskCommand, " cmd"), (.maskShift, " shift"), (.maskAlternate, " opt"), (.maskControl, " ctrl")]
        return all.filter { flags.contains($0.0) }.map(\.1).joined()
    }
}

setvbuf(stdout, nil, _IOLBF, 0)
let arguments = CommandLine.arguments
if arguments.count == 3, arguments[1] == "connect", let port = UInt16(arguments[2]) {
    let recorder = Recorder()
    recorder.live = true
    let client = Client(settings: ClientSettings(code: "abcd-efgh-jklm-np", address: "127.0.0.1"), port: port, output: recorder) {
        print("status \($0)")
    }
    client.start()
    while true { sleep(1) }
}

var failures = 0
func check<T: Equatable>(_ name: String, _ got: T, _ expected: T) {
    if got == expected { return print("ok   \(name)") }
    failures += 1
    print("FAIL \(name)\n     got      \(got)\n     expected \(expected)")
}

func key(_ scan: Int32, _ down: Bool, ext: UInt8 = 0, vk: Int32 = 0) -> Msg { Msg(.key, a: ext, b: down ? 1 : 0, x: scan, y: vk) }

let recorder = Recorder()
var sent: [Msg] = []
func guest(ctrlAsCommand: Bool = false, speed: Int = 100) -> GuestInput {
    recorder.log = []
    sent = []
    return GuestInput(output: recorder, speedPercent: speed, ctrlAsCommand: ctrlAsCommand) { sent.append($0) }
}

check("code is normalized", Pairing.normalize(" abcd-efgh-jklm-np "), "ABCDEFGHJKLMNP")
check("bad code is refused", Pairing.normalize("ABCD-EFGH-JKLM-N0"), nil)
check("code of the old length is refused", Pairing.normalize("ABCD-EFGH"), nil)

var input = guest()
input.handle(Msg(.move, x: 5))
input.handle(key(0x1E, true))
check("nothing happens before Enter", recorder.take(), [])
input.handle(Msg(.enter, a: 0, x: 32768))
input.handle(Msg(.move, x: 100, y: 10))
check("enters on the left, then moves", recorder.take(), ["move 4,399", "move 104,409"])
input.handle(Msg(.move, x: 0, y: 5000))
check("stops at the bottom", recorder.take(), ["move 104,799"])
input.handle(Msg(.move, x: -500, y: -399))
check("leaves through the left edge", sent, [Msg(.leave, x: Int32(400.0 / 799 * 65535))])
recorder.log = []
input.handle(Msg(.move, x: 50))
check("ignores movement after leaving", recorder.take(), [])

for (side, start, out) in [(UInt8(1), "move 995,399", Msg(.move, x: 50)), (2, "move 499,795", Msg(.move, y: 50)), (3, "move 499,4", Msg(.move, y: -50))] {
    input = guest()
    input.handle(Msg(.enter, a: side, x: 32768))
    check("enters from side \(side)", recorder.take(), [start])
    input.handle(out)
    check("leaves back to side \(side)", sent.map(\.type), [MsgType.leave.rawValue])
}

recorder.displays = [CGRect(x: 0, y: 0, width: 1000, height: 800), CGRect(x: -500, y: 0, width: 500, height: 800)]
input = guest()
input.handle(Msg(.enter, a: 0, x: 32768))
input.handle(Msg(.move, x: 550))
input.handle(Msg(.move, x: -100))
check("crosses between the Mac's own displays", recorder.take(), ["move -496,399", "move 54,399", "move -46,399"])
check("and does not leave there", sent, [])
recorder.displays = [recorder.displays[0]]

input = guest(speed: 50)
input.handle(Msg(.enter, a: 0, x: 0))
for _ in 0..<4 { input.handle(Msg(.move, x: 1)) }
check("slow speed keeps fractions", recorder.cursor.x, 6)

input = guest()
input.handle(Msg(.enter, a: 0, x: 32768))
_ = recorder.take()
for down: UInt8 in [1, 0, 1, 0] { input.handle(Msg(.button, a: 0, b: down)) }
check("double click", recorder.take(), ["button 0 down x1", "button 0 up x1", "button 0 down x2", "button 0 up x2"])
input.handle(Msg(.button, a: 1, b: 1))
input.handle(Msg(.move, x: -900))
input.handle(Msg(.button, a: 1, b: 0))
check("drag does not leave", recorder.take(), ["button 1 down x1", "move 0,399 drag 1", "button 1 up x1"])

for delta: Int32 in [120, -120, 20, 20, 20] { input.handle(Msg(.wheel, x: delta)) }
input.handle(Msg(.wheel, a: 1, x: 120))
check("wheel", recorder.take(), ["scroll 3,0", "scroll -3,0", "scroll 1,0", "scroll 0,3"])

for m in [key(0x5B, true, ext: 1), key(0x2E, true), key(0x2E, true), key(0x2E, false), key(0x5B, false, ext: 1)] { input.handle(m) }
check("Win+C is Cmd+C", recorder.take(), ["modifier 55 cmd", "key 8 down cmd", "key 8 down repeat cmd", "key 8 up cmd", "modifier 55"])
for m in [key(0x1D, true), key(0x2E, true), key(0x2E, false), key(0x1D, false)] { input.handle(m) }
check("Ctrl stays Ctrl", recorder.take(), ["modifier 59 ctrl", "key 8 down ctrl", "key 8 up ctrl", "modifier 59"])
for m in [key(0x3A, true), key(0x3A, true), key(0x3A, false), key(0, true, vk: 0xAF), key(0, false, vk: 0xAF)] { input.handle(m) }
check("Caps Lock and volume", recorder.take(), ["caps", "media volumeUp down", "media volumeUp up"])
input.handle(key(0x7F, true))
input.handle(key(0x1E, false))
check("unknown keys and stray releases are ignored", recorder.take(), [])

for m in [key(0x38, true), key(0x1E, true), Msg(.button, a: 0, b: 1), Msg(.leave)] { input.handle(m) }
check("everything is released on Leave", Array(recorder.take().suffix(3)), ["key 0 up opt", "modifier 58", "button 0 up x1"])

input = guest(ctrlAsCommand: true)
input.handle(Msg(.enter))
_ = recorder.take()
for m in [key(0x1D, true), key(0x1D, false), key(0x5B, true, ext: 1), key(0x5B, false, ext: 1)] { input.handle(m) }
check("Ctrl as Command", recorder.take(), ["modifier 55 cmd", "modifier 55", "modifier 59 ctrl", "modifier 59"])

// Real events, built but not posted.
var events: [CGEvent] = []
let system = SystemOutput { events.append($0) }
system.key(0x7B, down: true, isRepeat: true, flags: [.maskCommand])
system.modifier(0x37, flags: [.maskCommand])
system.move(to: CGPoint(x: 10, y: 20), dx: 3, dy: -4, button: 0, flags: [])
system.button(3, down: true, at: CGPoint(x: 10, y: 20), clicks: 2, flags: [])
system.scroll(up: 3, right: 1, flags: [])
system.media(.mute, down: true, isRepeat: false)
check("event types", events.map(\.type.rawValue), [10, 12, 6, 25, 22, 14])
check("key fields", [events[0].getIntegerValueField(.keyboardEventKeycode), events[0].getIntegerValueField(.keyboardEventAutorepeat)], [0x7B, 1])
check("key flags", events[0].flags.contains(.maskCommand), true)
check("drag deltas", [events[2].getIntegerValueField(.mouseEventDeltaX), events[2].getIntegerValueField(.mouseEventDeltaY)], [3, -4])
check("button fields", [events[3].getIntegerValueField(.mouseEventButtonNumber), events[3].getIntegerValueField(.mouseEventClickState)], [3, 2])
check("scroll fields", [events[4].getIntegerValueField(.scrollWheelEventDeltaAxis1), events[4].getIntegerValueField(.scrollWheelEventDeltaAxis2)], [3, -1])
check("displays are found", system.displays.isEmpty, false)

print(failures == 0 ? "All checks passed." : "\(failures) checks failed.")
exit(failures == 0 ? 0 : 1)
