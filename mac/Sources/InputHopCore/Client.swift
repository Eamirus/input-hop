import CryptoKit
import Foundation

public struct ClientSettings {
    public var code: String
    public var address: String
    public var speedPercent: Int
    public var ctrlAsCommand: Bool

    public init(code: String, address: String, speedPercent: Int = 100, ctrlAsCommand: Bool = false) {
        self.code = code
        self.address = address
        self.speedPercent = speedPercent
        self.ctrlAsCommand = ctrlAsCommand
    }
}

public enum ClientStatus { case connecting, connected, wrongVersion, wrongCode, hostNotFound, unreachable }

/// Connects to the computer with the mouse and reconnects until stop(). One object is one run.
public final class Client {
    public static let port: UInt16 = 45871

    private let settings: ClientSettings
    private let port: UInt16
    private let output: InputOutput
    private let onStatus: (ClientStatus) -> Void
    private let link = Link()
    private let finished = DispatchSemaphore(value: 0)
    private let lock = NSLock()
    private var stopFlag = false

    /// onStatus is called from the worker thread.
    public init(settings: ClientSettings, port: UInt16 = Client.port, output: InputOutput,
                onStatus: @escaping (ClientStatus) -> Void) {
        self.settings = settings
        self.port = port
        self.output = output
        self.onStatus = onStatus
    }

    public func start() {
        let thread = Thread { [self] in
            loop()
            finished.signal()
        }
        thread.name = "InputHop.client"
        thread.qualityOfService = .userInteractive
        thread.start()
    }

    /// Does not wait: a name lookup cannot be interrupted.
    public func stop() {
        lock.lock()
        stopFlag = true
        lock.unlock()
        link.interrupt()
    }

    /// Call once, after stop(), when the held keys must be released before the program exits.
    public func waitUntilFinished(seconds: Double) { _ = finished.wait(timeout: .now() + seconds) }

    public func takePing() -> PingStats { link.takePing() }

    private var stopped: Bool {
        lock.lock()
        defer { lock.unlock() }
        return stopFlag
    }

    private func pause(_ seconds: Double) {
        let end = Date().addingTimeInterval(seconds)
        while !stopped && Date() < end { usleep(100_000) }
    }

    private func loop() {
        guard let code = Pairing.normalize(settings.code) else { return onStatus(.wrongCode) }
        onStatus(.connecting)
        guard let master = Pairing.masterKey(normalizedCode: code) else { return }

        while !stopped {
            let addresses = resolve(settings.address)
            if addresses.isEmpty {
                onStatus(.hostNotFound)
                pause(3)
                continue
            }
            var socket: Int32 = -1
            for address in addresses where socket < 0 && !stopped { socket = connect(address, seconds: 3) }
            if socket < 0 {
                if !stopped { onStatus(.unreachable) }
                pause(2)
                continue
            }

            let input = GuestInput(output: output, speedPercent: settings.speedPercent,
                                   ctrlAsCommand: settings.ctrlAsCommand) { [link] in link.send($0) }
            let result = link.run(socket: socket, master: master,
                                  onReady: { onStatus(.connected) }, onMessage: input.handle)
            input.releaseAll()
            if stopped { break }
            switch result {
            case .wrongVersion: onStatus(.wrongVersion)
            case .wrongCode: onStatus(.wrongCode)
            case .disconnected: onStatus(.connecting)
            case .handshakeFailed: onStatus(.unreachable)
            }
            pause(1.5)
        }
    }

    /// Windows finds a bare computer name by itself. macOS needs ".local" for that.
    private func resolve(_ name: String) -> [sockaddr_in] {
        let found = lookup(name)
        return found.isEmpty && !name.contains(".") ? lookup(name + ".local") : found
    }

    private func lookup(_ name: String) -> [sockaddr_in] {
        var hints = addrinfo()
        hints.ai_family = AF_INET
        hints.ai_socktype = SOCK_STREAM
        var list: UnsafeMutablePointer<addrinfo>?
        guard getaddrinfo(name, String(port), &hints, &list) == 0 else { return [] }
        defer { freeaddrinfo(list) }
        return sequence(first: list, next: { $0?.pointee.ai_next }).compactMap { item in
            item?.pointee.ai_addr.withMemoryRebound(to: sockaddr_in.self, capacity: 1) { $0.pointee }
        }
    }

    private func connect(_ address: sockaddr_in, seconds: Double) -> Int32 {
        let fd = Darwin.socket(AF_INET, SOCK_STREAM, IPPROTO_TCP)
        guard fd >= 0 else { return -1 }
        let flags = fcntl(fd, F_GETFL)
        _ = fcntl(fd, F_SETFL, flags | O_NONBLOCK)
        var address = address
        let size = socklen_t(MemoryLayout<sockaddr_in>.size)
        var ok = withUnsafePointer(to: &address) {
            $0.withMemoryRebound(to: sockaddr.self, capacity: 1) { Darwin.connect(fd, $0, size) }
        } == 0
        if !ok && errno == EINPROGRESS {
            let end = Date().addingTimeInterval(seconds)
            while !stopped && Date() < end {
                var poller = pollfd(fd: fd, events: Int16(POLLOUT), revents: 0)
                if poll(&poller, 1, 100) <= 0 { continue }
                var error: Int32 = 0
                var errorSize = socklen_t(MemoryLayout<Int32>.size)
                ok = getsockopt(fd, SOL_SOCKET, SO_ERROR, &error, &errorSize) == 0 && error == 0
                break
            }
        }
        if !ok {
            close(fd)
            return -1
        }
        _ = fcntl(fd, F_SETFL, flags)
        return fd
    }
}
