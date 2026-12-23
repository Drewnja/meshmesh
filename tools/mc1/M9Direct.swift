// Optional MeshMesh extension for a local build of MeshCore One.
import CryptoKit
import Foundation
import MeshCore

extension PersistenceStore {
  // No suspension between validating the receive scope, looking up the
  // recipient, checking the stable key and saving. Never create an inbox alert.
  func importM9Direct(_ wire: MeshCore.ContactMessage, scope: ReceiveScope) throws -> (MessageDTO, ContactDTO)? {
    let radio = scope.radioID
    let prefix = wire.senderPublicKeyPrefix
    guard scope.isCurrent, wire.textType == 0xfd, prefix.count == 8,
          let first = prefix.first, let state = wire.signature?.first,
          state == 3 || state == 4,
          let device = try fetchDevice(radioID: radio), device.publicKey.count == 32 else { return nil }
    let keys = try fetchContactPublicKeysByPrefix(radioID: radio)[first, default: []].filter { $0.starts(with: prefix) }
    guard keys.count == 1, let peer = try fetchContact(radioID: radio, publicKey: keys[0]),
          peer.typeRawValue == 1, !peer.isBlocked else { return nil }
    let date = wire.senderTimestamp
    guard let stamp = UInt32(exactly: date.timeIntervalSince1970), stamp > 0 else { return nil }
    var raw = Data(device.publicKey.prefix(8))
    raw.append(prefix)
    withUnsafeBytes(of: stamp.littleEndian) { raw.append(contentsOf: $0) }
    raw.append(contentsOf: wire.text.utf8)
    let id = SHA256.hash(data: raw).withUnsafeBytes { UUID(uuid: $0.loadUnaligned(as: uuid_t.self)) }
    let status: MessageStatus = state == 3 ? .delivered : .failed
    if let old = try fetchMessage(id: id) {
      guard old.radioID == radio, old.contactID == peer.id, old.direction == .outgoing,
            old.status == .failed, status == .delivered, scope.isCurrent else { return nil }
      try updateMessageStatus(id: id, status: status)
    } else {
      let row = MessageDTO(id: id, radioID: radio, contactID: peer.id, channelIndex: nil,
        text: wire.text, timestamp: stamp, createdAt: date, direction: .outgoing, status: status,
        textType: .plain, ackCode: nil, pathLength: 255, snr: nil, senderKeyPrefix: nil,
        senderNodeName: nil, isRead: true, replyToID: nil, roundTripTime: nil, heardRepeats: 0,
        retryAttempt: 0, maxRetryAttempts: 0, failureSeen: true)
      guard scope.isCurrent else { return nil }
      try saveMessage(row)
      if date > (peer.lastMessageDate ?? .distantPast) {
        try updateContactLastMessage(contactID: peer.id, date: date)
      }
    }
    guard let saved = try fetchMessage(id: id) else { return nil }
    return (saved, peer)
  }
}
