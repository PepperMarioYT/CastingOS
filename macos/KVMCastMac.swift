// Copyright (c) 2026 PepperMarioYT. SPDX-License-Identifier: MIT. See LICENSES/MIT.txt.
import SwiftUI
import AppKit
import ScreenCaptureKit
import CoreMedia
import CoreVideo
import CoreImage
import AVFoundation
import AudioToolbox
import Darwin
import UniformTypeIdentifiers

// Native macOS 13+ sender. JPEG and optional ScreenCaptureKit system audio.
// No recording occurs until the user presses Start and grants OS permission.
struct FoundReceiver: Identifiable, Hashable {
    var host: String
    var port: UInt16
    var name: String
    var busy: Bool
    var id: String { "\(host):\(port)" }
}
enum CastError: LocalizedError {
    case message(String)
    var errorDescription: String? {
        switch self { case .message(let s): return s }
    }
}
enum CastQuality: String, CaseIterable, Identifiable {
    case fast = "Fast – up to 480p"
    case detail = "Detail – up to 1280 px wide"
    var id: Self { self }
    func dimensions(width: Int, height: Int) -> (Int, Int) {
        guard width > 0, height > 0 else { return (2, 2) }
        let scale = min(1.0, 1280.0 / Double(width), (self == .fast ? 480.0 : 1024.0) / Double(height))
        return (max(1, Int(Double(width) * scale)), max(1, Int(Double(height) * scale)))
    }
}
func packet(_ tag: String, _ w: UInt16, _ h: UInt16, _ payload: Data) -> Data {
    var d = Data(tag.utf8)
    var a = w.bigEndian, b = h.bigEndian, n = UInt32(payload.count).bigEndian
    withUnsafeBytes(of: &a) { d.append(contentsOf: $0) }
    withUnsafeBytes(of: &b) { d.append(contentsOf: $0) }
    withUnsafeBytes(of: &n) { d.append(contentsOf: $0) }
    d.append(payload)
    return d
}
func address(_ host: String, _ port: UInt16) throws -> sockaddr_in {
    var addr = sockaddr_in()
    addr.sin_len = UInt8(MemoryLayout<sockaddr_in>.size)
    addr.sin_family = sa_family_t(AF_INET)
    addr.sin_port = port.bigEndian
    guard host.withCString({ inet_pton(AF_INET, $0, &addr.sin_addr) }) == 1 else {
        throw CastError.message("Enter a valid IPv4 address.")
    }
    return addr
}
func findReceivers() -> [FoundReceiver] {
    let fd = Darwin.socket(AF_INET, SOCK_DGRAM, 0)
    guard fd >= 0 else { return [] }
    defer { Darwin.close(fd) }
    var one: Int32 = 1
    var timeout = timeval(tv_sec: 0, tv_usec: 250000)
    setsockopt(fd, SOL_SOCKET, SO_BROADCAST, &one, socklen_t(MemoryLayout<Int32>.size))
    setsockopt(fd, SOL_SOCKET, SO_RCVTIMEO, &timeout, socklen_t(MemoryLayout<timeval>.size))
    var nonce = UInt64.random(in: UInt64.min...UInt64.max)
    var query = Data("KVD2".utf8)
    withUnsafeBytes(of: &nonce) { query.append(contentsOf: $0) }
    guard var broadcast = try? address("255.255.255.255", 47568) else { return [] }
    query.withUnsafeBytes { bytes in
        withUnsafePointer(to: &broadcast) { p in
            p.withMemoryRebound(to: sockaddr.self, capacity: 1) {
                _ = Darwin.sendto(fd, bytes.baseAddress, bytes.count, 0, $0, socklen_t(MemoryLayout<sockaddr_in>.size))
            }
        }
    }
    var found: [String: FoundReceiver] = [:]
    let deadline = Date().addingTimeInterval(1.5)
    while Date() < deadline {
        var bytes = [UInt8](repeating: 0, count: 256)
        var peer = sockaddr_in(), len = socklen_t(MemoryLayout<sockaddr_in>.size)
        let got = bytes.withUnsafeMutableBytes { b in
            withUnsafeMutablePointer(to: &peer) { p in
                p.withMemoryRebound(to: sockaddr.self, capacity: 1) {
                    Darwin.recvfrom(fd, b.baseAddress, b.count, 0, $0, &len)
                }
            }
        }
        if got < 18 { continue }
        let expected = Data("KVR2".utf8) + query.dropFirst(4)
        guard Data(bytes.prefix(12)) == expected else { continue }
        let count = Int(bytes[17])
        guard count <= 64, got == 18 + count else { continue }
        let port = UInt16(bytes[12]) << 8 | UInt16(bytes[13])
        guard port > 0 else { continue }
        var output = [CChar](repeating: 0, count: Int(INET_ADDRSTRLEN))
        guard inet_ntop(AF_INET, &peer.sin_addr, &output, socklen_t(output.count)) != nil else { continue }
        let host = String(cString: output)
        let r = FoundReceiver(host: host, port: port, name: String(decoding: bytes[18..<(18+count)], as: UTF8.self), busy: bytes[16] != 0)
        found[r.id] = r
    }
    return found.values.sorted { $0.id < $1.id }
}

final class SocketLink {
    var flow = false
    private var fd: Int32
    init(host: String, port: UInt16) throws {
        var addr = try address(host, port)
        let sock = Darwin.socket(AF_INET, SOCK_STREAM, 0)
        guard sock >= 0 else { throw CastError.message("Cannot create socket.") }
        fd = sock
        var one: Int32 = 1
        var timeout = timeval(tv_sec: 4, tv_usec: 0)
        setsockopt(sock, SOL_SOCKET, SO_NOSIGPIPE, &one, socklen_t(MemoryLayout<Int32>.size))
        setsockopt(sock, SOL_SOCKET, SO_SNDTIMEO, &timeout, socklen_t(MemoryLayout<timeval>.size))
        setsockopt(sock, SOL_SOCKET, SO_RCVTIMEO, &timeout, socklen_t(MemoryLayout<timeval>.size))
        let oldFlags = fcntl(sock, F_GETFL)
        _ = fcntl(sock, F_SETFL, oldFlags | O_NONBLOCK)
        let connected = withUnsafePointer(to: &addr) {
            $0.withMemoryRebound(to: sockaddr.self, capacity: 1) {
                Darwin.connect(sock, $0, socklen_t(MemoryLayout<sockaddr_in>.size))
            }
        }
        if connected != 0 {
            var poller = pollfd(fd: sock, events: Int16(POLLOUT), revents: 0)
            var err: Int32 = 0, len = socklen_t(MemoryLayout<Int32>.size)
            if errno != EINPROGRESS || poll(&poller, 1, 5000) <= 0 ||
                getsockopt(sock, SOL_SOCKET, SO_ERROR, &err, &len) != 0 || err != 0 {
                Darwin.close(sock); fd = -1
                throw CastError.message("Could not reach the receiver.")
            }
        }
        _ = fcntl(sock, F_SETFL, oldFlags)
        setsockopt(sock, IPPROTO_TCP, TCP_NODELAY, &one, socklen_t(MemoryLayout<Int32>.size))
    }
    func write(_ data: Data) throws {
        try data.withUnsafeBytes { bytes in
            guard let ptr = bytes.baseAddress else { return }
            var n = 0
            while n < bytes.count {
                let ret = Darwin.send(fd, ptr.advanced(by: n), bytes.count - n, 0)
                guard ret > 0 else { throw CastError.message("Receiver disconnected.") }
                n += ret
            }
        }
    }
    func read(_ size: Int) throws -> Data {
        var d = Data(count: size)
        try d.withUnsafeMutableBytes { (bytes: UnsafeMutableRawBufferPointer) in
            guard let p = bytes.baseAddress else { return }
            var n = 0
            while n < size {
                let ret = Darwin.recv(fd, p.advanced(by: n), size - n, 0)
                guard ret > 0 else { throw CastError.message("Receiver closed the pairing connection.") }
                n += ret
            }
        }
        return d
    }
    func mediaReply(seconds: Int) throws -> UInt8 {
        let deadline = Date().addingTimeInterval(Double(seconds))
        while Date() < deadline {
            if Task.isCancelled { throw CancellationError() }
            var p = pollfd(fd: fd, events: Int16(POLLIN), revents: 0)
            let ready = poll(&p, 1, 250)
            if ready < 0 && errno != EINTR { throw CastError.message("Media connection failed.") }
            if ready > 0 { return try read(1)[0] }
        }
        throw CastError.message("Media transfer timed out.")
    }
    func close() {
        if fd >= 0 { Darwin.shutdown(fd, SHUT_RDWR); Darwin.close(fd); fd = -1 }
    }
    deinit { close() }
}

final class NativeCaster: NSObject, ObservableObject, SCStreamOutput, SCStreamDelegate {
    @Published var status = "Ready"
    @Published var running = false
    private let output = DispatchQueue(label: "CastingOS.capture", qos: .userInitiated)
    private let ci = CIContext()
    private var stream: SCStream?
    private var link: SocketLink?
    private var failed = false
    private var generation = UUID()

    @MainActor func start(host: String, port: UInt16, pin: String, audio: Bool, quality: CastQuality) {
        if running { return }
        guard pin.utf8.count == 8, pin.utf8.allSatisfy({ $0 >= 48 && $0 <= 57 }) else {
            status = "Enter the eight-digit pairing code."; return
        }
        let token = UUID();generation = token
        running = true;status = "Requesting screen capture…";output.sync { failed = false }
        Task {
            do {
                let content = try await SCShareableContent.excludingDesktopWindows(false, onScreenWindowsOnly: true)
                guard generation == token && running else { return }
                guard let display = content.displays.first else { throw CastError.message("No display is available.") }
                let conn = try await Task.detached { () throws -> SocketLink in
                    let c = try SocketLink(host: host, port: port)
                    try c.write(Data(("KVC2" + pin).utf8))
                    guard try c.read(4) == Data("OK2!".utf8) else { throw CastError.message("Pairing rejected; check the new code.") }
                    let caps = try c.read(4)
                    guard caps.last.map({ $0 & 1 != 0 }) == true else { throw CastError.message("Receiver does not support JPEG.") }
                    if caps.last.map({ $0 & 16 != 0 }) == true {
                        try c.write(packet("FLW2", 0, 0, Data([1])))
                        let format = try c.read(8)
                        guard format.prefix(4) == Data("FMT2".utf8) else { throw CastError.message("Receiver pacing negotiation failed.") }
                        c.flow = true
                    }
                    return c
                }.value
                guard generation == token && running else { conn.close();return }
                let filter = SCContentFilter(display: display, excludingWindows: [])
                let config = SCStreamConfiguration()
                let (width, height) = quality.dimensions(width: display.width, height: display.height)
                config.width = max(2, width / 2 * 2)
                config.height = max(2, height / 2 * 2)
                config.minimumFrameInterval = CMTime(value: 1, timescale: 15)
                config.pixelFormat = kCVPixelFormatType_32BGRA;config.queueDepth = 3
                config.showsCursor = true;config.capturesAudio = audio
                config.excludesCurrentProcessAudio = true
                config.sampleRate = 48000;config.channelCount = 2
                let sc = SCStream(filter: filter, configuration: config, delegate: self)
                try sc.addStreamOutput(self, type: .screen, sampleHandlerQueue: output)
                if audio { try sc.addStreamOutput(self, type: .audio, sampleHandlerQueue: output) }
                output.sync { self.link = conn }
                stream = sc
                try await sc.startCapture()
                guard generation == token && running else { try? await sc.stopCapture();return }
                status = "Casting JPEG" + (audio ? " + system audio" : "") + " • trusted LAN only"
            } catch {
                guard generation == token else { return }
                let old = stream;stream = nil
                try? await old?.stopCapture()
                output.sync { self.link?.close();self.link = nil }
                running = false;status = error.localizedDescription
            }
        }
    }

    @MainActor func stop() {
        guard running else { return }
        generation = UUID()
        status = "Stopping…"
        let old = stream;stream = nil
        Task {
            try? await old?.stopCapture()
            output.sync { self.link?.close();self.link = nil }
            self.running = false;self.status = "Disconnected."
        }
    }

    func stream(_ stream: SCStream, didStopWithError error: Error) {
        DispatchQueue.main.async { self.status = error.localizedDescription;self.stop() }
    }

    func stream(_ stream: SCStream, didOutputSampleBuffer sample: CMSampleBuffer, of outputType: SCStreamOutputType) {
        guard let link = link, !failed, CMSampleBufferIsValid(sample) else { return }
        do {
            if outputType == .screen, let pixel = CMSampleBufferGetImageBuffer(sample) {
                let age = CMTimeGetSeconds(CMClockGetTime(CMClockGetHostTimeClock())) - CMTimeGetSeconds(CMSampleBufferGetPresentationTimeStamp(sample))
                if age > 0.25 && age < 60 { return }
                let image = CIImage(cvPixelBuffer: pixel)
                guard let cg = ci.createCGImage(image, from: image.extent) else { return }
                let w = cg.width, h = cg.height
                guard w <= 1280,h <= 1024,w>0,h>0,
                    let jpg = NSBitmapImageRep(cgImage: cg).representation(using: .jpeg, properties: [.compressionFactor: 0.60]) else { return }
                try link.write(packet("JPG2", UInt16(w), UInt16(h), jpg))
                if link.flow {
                    let ack = try link.read(8)
                    guard ack.prefix(4) == Data("ACK2".utf8) else { throw CastError.message("Receiver acknowledgement failed.") }
                }
            } else if outputType == .audio {
                try sendAudio(sample, link: link)
            }
        } catch {
            failed = true
            DispatchQueue.main.async { self.stop();self.status = error.localizedDescription }
        }
    }

    private func sendAudio(_ sample: CMSampleBuffer, link: SocketLink) throws {
        guard let desc = CMSampleBufferGetFormatDescription(sample) else { return }
        let format = AVAudioFormat(cmAudioFormatDescription: desc)
        let count = CMSampleBufferGetNumSamples(sample)
        guard format.sampleRate == 48000, format.channelCount == 2, count > 0, count <= 48000,
              let pcm = AVAudioPCMBuffer(pcmFormat: format, frameCapacity: AVAudioFrameCount(count)) else { return }
        pcm.frameLength = AVAudioFrameCount(count)
        guard CMSampleBufferCopyPCMDataIntoAudioBufferList(sample, at: 0, frameCount: Int32(count), into: pcm.mutableAudioBufferList) == noErr else { return }
        let floating = pcm.floatChannelData
        let integer = pcm.int16ChannelData
        guard floating != nil || integer != nil else { return }
        for start in stride(from: 0, to: count, by: 960) {
            var data = Data();data.reserveCapacity(min(960, count-start)*4)
            for i in start..<min(count,start+960) {
                for c in 0..<2 {
                    let plane = format.isInterleaved ? 0 : c
                    let index = format.isInterleaved ? i*2+c : i
                    var x: Int16 = 0
                    if let f = floating {
                        let value = f[plane][index]
                        if value.isFinite { x = Int16(max(-1, min(1, value))*32767) }
                    } else if let v = integer { x = v[plane][index] }
                    x = x.littleEndian
                    withUnsafeBytes(of: &x) { data.append(contentsOf: $0) }
                }
            }
            try link.write(packet("AUD2",48000,2,data))
        }
    }
}

// File sharing uses the separate, locally approved KMS1 connection.
func shareMedia(host: String, pin: String, url: URL, status: @escaping (String) -> Void) throws {
    let name = url.lastPathComponent
    let ext = url.pathExtension.lowercased()
    guard pin.utf8.count == 8, pin.utf8.allSatisfy({ $0 >= 48 && $0 <= 57 }) else { throw CastError.message("Enter the eight-digit pairing code.") }
    guard name.utf8.count >= 5, name.utf8.count <= 96, !name.hasPrefix("."), !name.hasPrefix(" "), !name.contains(".."),
          name.utf8.allSatisfy({ ($0 >= 65 && $0 <= 90) || ($0 >= 97 && $0 <= 122) || ($0 >= 48 && $0 <= 57) || [32,45,46,95].contains($0) }),
          ["jpg","jpeg","png","webp","bmp","gif","wav","mp3","flac","ogg","mp4","mkv","webm"].contains(ext) else { throw CastError.message("Choose a supported media file with a simple filename.") }
    let scope = url.startAccessingSecurityScopedResource()
    defer { if scope { url.stopAccessingSecurityScopedResource() } }
    let values = try url.resourceValues(forKeys: [.isRegularFileKey, .fileSizeKey])
    guard values.isRegularFile == true, let size = values.fileSize, size >= 12, size <= (["jpg","jpeg","png","webp","bmp","gif"].contains(ext) ? 16 * 1024 * 1024 : 512 * 1024 * 1024) else {
        throw CastError.message("Media file is empty or too large.")
    }
    let f = try FileHandle(forReadingFrom: url); defer { try? f.close() }
    let link = try SocketLink(host: host, port: 47569); defer { link.close() }
    var header = Data(("KMS1" + pin).utf8)
    var count = UInt64(size).bigEndian, nameLength = UInt16(name.utf8.count).bigEndian
    withUnsafeBytes(of: &count) { header.append(contentsOf: $0) }
    withUnsafeBytes(of: &nameLength) { header.append(contentsOf: $0) }
    header.append(contentsOf: name.utf8)
    try link.write(header); status("Approve the file on Casting OS…")
    guard try link.mediaReply(seconds: 40) == 65 else { throw CastError.message("Receiver declined the file.") }
    var sent = 0, last = -1
    while sent < size {
        if Task.isCancelled { throw CancellationError() }
        guard let bytes = try f.read(upToCount: min(65536, size-sent)), !bytes.isEmpty else { throw CastError.message("File changed during transfer.") }
        try link.write(bytes);sent += bytes.count
        let percent = sent * 100 / size
        if percent != last { status("Sending \(name): \(percent)%");last = percent }
    }
    status("Waiting for the receiver to save the file…")
    guard try link.mediaReply(seconds: 25) == 83 else { throw CastError.message("Receiver could not save the file.") }
    status("Saved \(name) to Media Player.")
}
struct SenderView: View {
    @StateObject var caster = NativeCaster()
    @State private var host = ""
    @State private var pin = ""
    @State private var audio = false
    @State private var quality: CastQuality = .fast
    @State private var searching = false
    @State private var devices: [FoundReceiver] = []
    @State private var selection = ""
    @State private var transfer: Task<Void, Never>?
    @State private var transferBusy = false
    @State private var message = ""
    private var busy: Bool { caster.running || transferBusy || searching }
    var body: some View {
        VStack(alignment: .leading, spacing: 16) {
            HStack(alignment: .center, spacing: 12) {
                Image(systemName: "display").font(.system(size: 32, weight: .light))
                VStack(alignment: .leading, spacing: 3) {
                    Text("KVMCast").font(.system(size: 28, weight: .semibold))
                    Text("Cast to a nearby display").foregroundStyle(.secondary)
                }
            }
            Divider()
            VStack(alignment: .leading, spacing: 9) {
                Text("Receiver").font(.headline)
                HStack {
                    Picker("", selection: $selection) {
                        Text("Enter manually").tag("")
                        ForEach(devices.filter { !$0.busy }) { d in Text("\(d.name) — \(d.host)").tag(d.id) }
                    }.labelsHidden().onChange(of: selection) { value in
                        if let d = devices.first(where: { $0.id == value }) { host = d.host }
                    }
                    Button(searching ? "Finding…" : "Find") {
                        searching = true;message = ""
                        Task {
                            devices = await Task.detached { findReceivers() }.value
                            let idle = devices.filter { !$0.busy }
                            selection = idle.count == 1 ? idle[0].id : ""
                            if idle.count == 1 { host = idle[0].host }
                            message = idle.isEmpty ? "No idle receivers found. Enter an address manually." : "Select a receiver and enter its pairing code."
                            searching = false
                        }
                    }
                }
                TextField("Receiver IPv4 address", text: $host)
                Text("Pairing code").font(.headline).padding(.top, 4)
                SecureField("8 digits shown on the receiver", text: $pin)
                Text("Screen quality").font(.headline).padding(.top, 4)
                Picker("", selection: $quality) { ForEach(CastQuality.allCases) { Text($0.rawValue).tag($0) } }.labelsHidden()
                Toggle("Share system audio", isOn: $audio)
            }.disabled(busy)
            HStack {
                Button {
                    message = ""
                    let actualPort = devices.first(where: { $0.id == selection && $0.host == host })?.port ?? 47567
                    caster.start(host: host, port: actualPort, pin: pin, audio: audio, quality: quality)
                } label: { Text("Start casting").frame(maxWidth: .infinity) }
                .buttonStyle(.borderedProminent).keyboardShortcut(.defaultAction).disabled(busy)
                Button("Stop") {
                    if transferBusy { transfer?.cancel() } else { caster.stop() }
                }.disabled(!caster.running && !transferBusy)
            }
            Button {
                let panel = NSOpenPanel()
                panel.allowedContentTypes = ["jpg","jpeg","png","webp","bmp","gif","wav","mp3","flac","ogg","mp4","mkv","webm"].compactMap { UTType(filenameExtension: $0) }
                panel.canChooseDirectories = false;panel.allowsMultipleSelection = false
                guard panel.runModal() == .OK, let url = panel.url else { return }
                let address = host, code = pin
                transferBusy = true;message = "Connecting…"
                transfer = Task.detached {
                    do { try shareMedia(host: address, pin: code, url: url) { text in DispatchQueue.main.async { message = text } } }
                    catch { await MainActor.run { message = error is CancellationError ? "Cancelled." : error.localizedDescription } }
                    await MainActor.run { transferBusy = false;transfer = nil }
                }
            } label: { Text("Share media…").frame(maxWidth: .infinity) }.disabled(busy)
            Text(message.isEmpty ? caster.status : message).frame(maxWidth: .infinity, minHeight: 40, alignment: .leading).padding(12).background(Color.primary.opacity(0.07),in: RoundedRectangle(cornerRadius: 8))
            Text("Trusted LAN only: screen and files are not encrypted.").font(.caption).foregroundStyle(.secondary)
        }.padding(26).frame(minWidth: 470, minHeight: 540)
    }
}
@main struct KVMCastMacApp: App {
    var body: some Scene {
        WindowGroup { SenderView() }
    }
}

