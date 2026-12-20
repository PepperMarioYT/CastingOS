# KVMCast 0.5.1 — wire revision 2 (experimental)

IPv4 TCP port 47567. Sender and receiver are on an authorized private LAN.
All header integers are unsigned network byte order. Pairing and media are
plaintext; this protocol does not provide cryptographic authentication or
confidentiality.

## Pairing and codec negotiation

- Legacy: exactly 12 bytes `KVC1` + eight ASCII digits. Reply `OKAY` or `NOPE`;
  legacy supports only FRM1. Existing 0.4 sender works with 0.5.
- Revision 2: exactly 12 bytes `KVC2` + eight ASCII digits. Reply `OK2!` plus
  uint32 capability mask, or `NOPE`. Bits: 1 JPEG, 2 H.264, 4 PCM audio, 8 legacy
  zlib, 16 optional frame pacing and larger non-16:9 dimensions. The receiver rotates the PIN on disconnect and temporarily rate limits
  repeated failures. Single paired sender only.

## Packet header and payload

| Offset | Size | Meaning |
|---|---:|---|
| 0 | 4 | ASCII packet tag |
| 4 | 2 | Video width or audio sample rate |
| 6 | 2 | Video height or audio channels |
| 8 | 4 | Payload length |
| 12 | variable | Payload |

- `FRM1`: zlib-compressed RGB888, decoded byte count exactly width × height × 3.
- `JPG2`: one 8-bit JPEG, expected dimensions match the header. Max 1280x1024 with 0.5.1.
- `H264`: one Annex B access unit; low-latency baseline stream with SPS/PPS
  at keyframes, no B-frames. Receiver verifies decoded dimensions against header.
  Decoder state is kept until replaced with JPEG or disconnected. If the
  decoder fails, the session ends and the user can select JPEG for the next
  pairing. Sender-side encoder failure can switch to JPEG within a session.
- `AUD2`: 48000 sample rate, two channels, signed 16-bit little-endian
  interleaved stereo PCM. Up to 3840 bytes (20 ms), multiple of four bytes.

All 0.5.1 video dimensions are bounded to 1280x1024; older receivers are limited to 1280x720; compressed payloads are bounded
to raw maximum plus 64 KiB. Decoding is performed by a separate worker for JPEG
and H.264, with privileges dropped and bounded address space. Audio playback is
a separate ALSA worker with a bounded datagram queue. Audio is best effort; no
timestamps, A/V sync or retransmission protocol beyond TCP. Malformed packets
are rejected; a new paired session is required. No remote input.

## Optional 0.5.1 frame pacing

If the receiver advertises capability bit 16, a revision-2 sender may send
an initial `FLW2` packet (width=0, height=0, length=1, payload byte 1) before
any video. It must wait for an 8-byte reply: `FMT2` followed by uint16 native
display width and uint16 native display height (zero if unknown).

After each video packet, the receiver sends an 8-byte `ACK2` followed by a
uint32 processing time in milliseconds from parsed video header through
render/dispatch. Even a valid H.264 access unit without output is acknowledged.
Only one video packet should be outstanding at once; audio packets are
permitted between video packets and are not acknowledged. The sender can
derive the next capture cadence from feedback; this is not a synchronized
end-to-end latency measurement. Existing 0.5 and legacy senders never send
FLW2, so they never receive unsolicited acknowledgements. A malformed or
repeated FLW2 is rejected.

## Receiver discovery

UDP 47568. Query: ASCII `KVD2` + eight random bytes. Reply:
`KVR2` + the identical eight bytes + uint16 TCP port + uint16 capability mask +
one byte busy flag + one byte UTF-8 receiver name length + name bytes.
Receivers rate limit queries; only active/enabled receivers answer. No PIN,
credentials, or screen data is included in discovery. Discovery is not
authenticated, so use the displayed PIN and the correct receiver address.

## KMS1 media sharing (0.7 Beta 1)

Separate IPv4 TCP port 47569. This transfer protocol is not encrypted:
use only a trusted LAN. No remote filesystem paths, overwrites or execution.

Client header: 4 bytes ASCII KMS1, 8 ASCII bytes for the current pairing
code, 8-byte unsigned file size (network byte order), 2-byte unsigned UTF-8
filename length (network byte order), and that many filename bytes. The
implementation limits names to 5–96 ASCII letters, numbers, spaces, dots,
underscores and hyphens, rejects dot-prefixed names and consecutive dots,
and accepts JPG/JPEG, PNG and WAV extensions only.

The receiver asks for explicit local approval. One-byte reply A means
accepted; D means declined or invalid pairing; E means rejected/error.
The client then sends exactly the advertised number of bytes. A final
S means storage succeeded; E or D means error/cancellation. Senders must
wait for S before reporting success. One transfer at a time. Photo limits
and installed/live storage limits are documented in BETA-NOTES.md.
