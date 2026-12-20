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

    @MainActor func start(host: String, port: UInt16, pin: String, audio: Bool) {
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
                let scale = min(1.0, 854.0 / Double(display.width), 480.0 / Double(display.height))
                config.width = max(2, Int(Double(display.width) * scale) / 2 * 2)
                config.height = max(2, Int(Double(display.height) * scale) / 2 * 2)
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
                guard w <= 1280,h <= 720,w>0,h>0,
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

struct SenderView: View {
    @StateObject var caster = NativeCaster()
    @State private var host = ""
    @State private var port: UInt16 = 47567
    @State private var pin = ""
    @State private var audio = false
    @State private var searching = false
    @State private var devices: [FoundReceiver] = []
    @State private var selection = ""
    var body: some View {
        VStack(alignment: .leading, spacing: 17) {
            Text("KVMCast").font(.system(size: 30, weight: .semibold))
            Text("Native macOS sender").foregroundStyle(.secondary)
            HStack {
                Picker("Receiver", selection: $selection) {
                    Text("Enter manually").tag("")
                    ForEach(devices) { d in Text("\(d.name) — \(d.host)\(d.busy ? " (busy)" : "")").tag(d.id) }
                }.onChange(of: selection) { value in
                    if let d = devices.first(where: { $0.id == value }) { host = d.host;port = d.port }
                }
                Button(searching ? "Finding…" : "Find") {
                    searching = true
                    Task {
                        devices = await Task.detached { findReceivers() }.value
                        if let first = devices.first { selection = first.id;host = first.host;port = first.port }
                        searching = false
                    }
                }.disabled(searching)
            }.disabled(caster.running)
            TextField("Receiver IPv4 address", text: $host).disabled(caster.running)
            SecureField("Eight-digit pairing code", text: $pin).disabled(caster.running)
            Toggle("Share system audio", isOn: $audio).disabled(caster.running)
            Text(caster.status).foregroundStyle(.secondary).frame(maxWidth: .infinity, alignment: .leading)
            HStack {
                Button("Start casting") { caster.start(host: host, port: port, pin: pin, audio: audio);pin = "" }
                    .keyboardShortcut(.defaultAction).disabled(caster.running)
                Button("Stop") { caster.stop() }.disabled(!caster.running)
            }
            Spacer()
            Text("JPEG • up to 854 × 480 • 15 FPS • unencrypted LAN transport").font(.caption).foregroundStyle(.secondary)
        }.padding(26).frame(minWidth: 470, minHeight: 390)
    }
}
@main struct KVMCastMacApp: App {
    var body: some Scene {
        WindowGroup { SenderView().preferredColorScheme(.dark) }
    }
}
