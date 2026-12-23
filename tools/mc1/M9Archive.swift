// Private companion extension. This task starts after the normal initial poll.
// Each fragment releases the session serializer; a live message can preempt history.
import CryptoKit
import Foundation
import MeshCore

enum M9Archive {
  enum Failure: Error { case invalid, unavailable }
  struct Chat: Decodable, Sendable {
    let chat: String
    let count: Int
    let peer, generation: String?
  }
  struct Page: Decodable, Sendable {
    let chat: String
    let total, first: Int
    let messages: [Row]
  }
  struct Row: Decodable, Sendable {
    let index, status, `protocol`: Int
    let source, destination, name, text: String
    let outgoing: Bool
    let app: Bool?
    let session, time: UInt32
    let sent_stamp: UInt32?
  }
  enum Target: Sendable {
    case direct(ContactDTO)
    case channel(ChannelDTO)
    var id: UUID {
      switch self {
      case .direct(let p): p.id
      case .channel(let c): c.id
      }
    }
  }

  typealias Exchange = @Sendable (Data) async throws -> Data
  static func request<T: Decodable>(_ type: T.Type, _ args: String,
                                     scope: ReceiveScope, exchange: Exchange) async throws -> T {
    let bytes = try await fragments(args, scope: scope, exchange: exchange)
    return try JSONDecoder().decode(type, from: bytes)
  }

  static func fragments(_ args: String, scope: ReceiveScope, exchange: Exchange) async throws -> Data {
    let token = UInt32.random(in: 1...UInt32.max).littleEndian
    var buffer = Data()
    for seq in 0..<UInt32(65536) {
      try Task.checkCancellation()
      guard scope.isCurrent else { throw CancellationError() }
      var query = Data([124, 77, 57])
      withUnsafeBytes(of: token) { query.append(contentsOf: $0) }
      withUnsafeBytes(of: seq.littleEndian) { query.append(contentsOf: $0) }
      if seq == 0 { query.append(contentsOf: args.utf8) }
      let reply = try await exchange(query)
      guard (12...176).contains(reply.count), reply.prefix(11) == query.prefix(11),
            reply[11] < 2 else { throw Failure.unavailable }
      buffer.append(reply.dropFirst(12))
      guard buffer.count <= 4 * 1024 * 1024 else { throw Failure.invalid }
      if reply[11] == 1 { return buffer }
      try await Task.sleep(for: .milliseconds(5))
    }
    throw Failure.invalid
  }

  static func run(store: PersistenceStore, scope: ReceiveScope, exchange: Exchange,
                  changed: @Sendable () async -> Void) async throws {
    let chats = try await request([Chat].self, "chats", scope: scope, exchange: exchange)
    for entry in chats {
      try Task.checkCancellation()
      guard scope.isCurrent else { throw CancellationError() }
      guard (1...8388607).contains(entry.count),
            let target = try await store.m9Target(entry, radio: scope.radioID) else { continue }
      let key = "meshmesh.archive.1.\(scope.radioID).\(target.id)"
      let state = UserDefaults.standard.dictionary(forKey: key)
      let saved = state?["next"] as? Int ?? 0
      let same = (0...entry.count).contains(saved) && state?["generation"] as? String == (entry.generation ?? "")
      var next = same ? saved : 0
      var retry = Set(same ? (state?["retry"] as? [Int] ?? []).filter { (0..<next).contains($0) } : [])
      var outstanding = retry.sorted(by: >)
      while !outstanding.isEmpty || next < entry.count {
        let first = outstanding.popLast() ?? next
        let end = min(first + 16, entry.count)
        let page = try await request(Page.self, "\(entry.chat) \(end) \(end-first)",
                                     scope: scope, exchange: exchange)
        let indices = page.messages.map(\.index)
        guard page.chat == entry.chat, page.first == first, page.total >= entry.count,
              indices.allSatisfy({ (first..<end).contains($0) }),
              indices == Set(indices).sorted() else { throw Failure.invalid }
        let inserted = try await store.importM9Page(page, target: target, scope: scope)
        guard scope.isCurrent else { throw CancellationError() }
        if inserted { await changed() }
        // A bad sector or a pending ACK must not hide later messages.
        let pending = page.messages.contains { $0.outgoing && $0.app != true &&
          ($0.status == 1 || ($0.status == 2 && entry.peer != nil)) }
        if pending || indices.count != end-first { retry.insert(first) } else { retry.remove(first) }
        next = max(next, end)
        UserDefaults.standard.set(["next": next, "retry": Array(retry),
                                   "generation": entry.generation ?? ""], forKey: key)
      }
    }
  }

  // Checkpoint each independently committed block. A stop during a block only
  // replays that block. Deletions on the radio never delete the phone's data.
  static func nodes(store: PersistenceStore, scope: ReceiveScope, exchange: Exchange) async throws {
    for base in stride(from: 0, to: 4096, by: 32) {
      let key = "meshmesh.nodes.1.\(scope.radioID).\(base)"
      let known = UserDefaults.standard.string(forKey: key) ?? "0"
      let data = try await fragments("nodes \(base) \(known)", scope: scope, exchange: exchange)
      guard data.count >= 12, data.prefix(2) == Data("N9".utf8),
            (data.count - 12) % 106 == 0, data.count <= 12 + 32 * 106,
            data[2] <= 1, data[3] <= 1, scope.isCurrent else { throw Failure.invalid }
      let mark = hex(Data(data[4..<12].reversed()))
      if data[3] == 0 {
        try await store.importM9Nodes(data, scope: scope)
        UserDefaults.standard.set(mark, forKey: key)
      } else if mark != known || data.count != 12 {
        throw Failure.invalid
      }
      if data[2] == 0 { return }
    }
  }

  static func hex(_ data: Data) -> String {
    data.map { String(format: "%02X", $0) }.joined()
  }

  static func channelID(_ channel: ChannelDTO) -> String {
    if channel.secret == ChannelService.publicChannelSecret { return "ALL" }
    let id = "FF" + hex(Data(SHA256.hash(data: channel.secret).prefix(7)))
    return id == "FFFFFFFFFFFFFFFF" ? "FFFFFFFFFFFFFFFE" : id
  }
}

extension PersistenceStore {
  func m9Target(_ entry: M9Archive.Chat, radio: UUID) throws -> M9Archive.Target? {
    if let key = entry.peer {
      guard key.utf8.count == 64, let first = UInt8(key.prefix(2), radix: 16),
            UInt64(key.prefix(16), radix: 16) == UInt64(entry.chat, radix: 16),
            let full = try fetchContactPublicKeysByPrefix(radioID: radio)[first]?.first(where: {
              M9Archive.hex($0) == key
            }), let contact = try fetchContact(radioID: radio, publicKey: full),
            !contact.isBlocked, contact.typeRawValue == 1 else { return nil }
      return .direct(contact)
    }
    guard entry.chat == "ALL" || entry.chat.hasPrefix("FF") else { return nil }
    let matches = try fetchChannels(radioID: radio).filter {
      $0.isEnabled && $0.secret.count == 16 && M9Archive.channelID($0) == entry.chat
    }
    return matches.count == 1 ? .channel(matches[0]) : nil
  }

  func importM9Page(_ page: M9Archive.Page, target: M9Archive.Target, scope: ReceiveScope) throws -> Bool {
    let radio = scope.radioID
    guard scope.isCurrent, let device = try fetchDevice(radioID: radio), device.publicKey.count == 32
    else { throw CancellationError() }
    let own = UInt64(M9Archive.hex(device.publicKey.prefix(8)), radix: 16)
    var peer: ContactDTO?
    var channel: ChannelDTO?
    var blocked: Set<String> = []
    switch target {
    case .direct(let p):
      guard let current = try fetchContact(radioID: radio, publicKey: p.publicKey),
            current.id == p.id, !current.isBlocked, current.typeRawValue == 1 else { throw CancellationError() }
      peer = current
    case .channel(let c):
      guard let current = try fetchChannel(radioID: radio, index: c.index),
            current.id == c.id, current.secret == c.secret, current.isEnabled else { throw CancellationError() }
      channel = current
      blocked = Set(try fetchBlockedChannelSenders(radioID: radio).map { $0.name.lowercased() })
    }

    var changed = false
    var newest = peer?.lastMessageDate ?? channel?.lastMessageDate ?? .distantPast
    for row in page.messages {
      guard scope.isCurrent else { throw CancellationError() }
      guard row.protocol == 2, !row.text.isEmpty, row.app != true else { continue }
      let stamp = row.outgoing ? (row.sent_stamp ?? 0) : row.session
      guard stamp != 0 else { continue }
      if row.outgoing {
        guard UInt64(row.source, radix: 16) == own, row.destination == page.chat else { continue }
        if let peer {
          guard row.status == 3 || row.status == 4 else { continue }
          let copy = MeshCore.ContactMessage(senderPublicKeyPrefix: peer.publicKey.prefix(8),
            pathLength: 255, textType: 0xfd, senderTimestamp: Date(timeIntervalSince1970: Double(stamp)),
            signature: Data([UInt8(row.status)]), text: row.text, snr: nil)
          if try importM9Direct(copy, scope: scope) != nil { changed = true }
          continue
        }
        guard row.status == 2 || row.status == 3 else { continue }
      } else if peer != nil {
        guard row.source == page.chat, UInt64(row.destination, radix: 16) == own else { continue }
      }
      if channel != nil {
        guard row.destination == page.chat, !blocked.contains(row.name.lowercased()) else { continue }
      }
      let sender = channel != nil ? row.name : nil
      let key = DeduplicationKey.contentBased(contactID: peer?.id, channelIndex: channel?.index,
        senderNodeName: sender, timestamp: stamp, content: row.text)
      if try isDuplicateMessage(deduplicationKey: key, radioID: radio) { continue }
      let date = Date(timeIntervalSince1970: Double(row.time == 0 ? stamp : row.time))
      let dto = MessageDTO(id: UUID(), radioID: radio, contactID: peer?.id, channelIndex: channel?.index,
        text: row.text, timestamp: stamp, createdAt: date, direction: row.outgoing ? .outgoing : .incoming,
        status: row.outgoing ? .sent : .delivered, textType: .plain, ackCode: nil, pathLength: 255, snr: nil,
        senderKeyPrefix: peer?.publicKey.prefix(6), senderNodeName: sender, isRead: true, replyToID: nil,
        roundTripTime: nil, heardRepeats: 0, retryAttempt: 0, maxRetryAttempts: 0, deduplicationKey: key,
        mentionSeen: true, failureSeen: true)
      if peer != nil, try savedDirectMessage(dto, timestamp: stamp, body: Data(row.text.utf8)) != nil { continue }
      try saveMessage(dto)
      changed = true
      newest = max(newest, date)
    }
    if changed, newest != .distantPast {
      if let channel, newest > (channel.lastMessageDate ?? .distantPast) {
        try updateChannelLastMessage(channelID: channel.id, date: newest)
      }
      if let peer, let current = try fetchContact(id: peer.id), newest > (current.lastMessageDate ?? .distantPast) {
        try updateContactLastMessage(contactID: peer.id, date: newest)
      }
    }
    return changed
  }
}

extension PersistenceStore {
  func importM9Nodes(_ data: Data, scope: ReceiveScope) throws {
    guard scope.isCurrent, let device = try fetchDevice(radioID: scope.radioID) else { throw CancellationError() }
    let contacts = Set(try fetchContacts(radioID: scope.radioID).map(\.publicKey))
    var entries: [(frame: ContactFrame, receivedAt: Date)] = []
    for i in stride(from: 12, to: data.count, by: 106) {
      func number(_ at: Int) -> UInt32 {
        data.withUnsafeBytes { UInt32(littleEndian: $0.loadUnaligned(fromByteOffset: i+at, as: UInt32.self)) }
      }
      let key = Data(data[i..<i+32])
      guard key != device.publicKey, !contacts.contains(key),
            let type = ContactType(rawValue: data[i+80]),
            let name = String(bytes: data[i+32..<i+64].prefix { $0 != 0 }, encoding: .utf8) else { continue }
      let lat = Double(Int32(bitPattern: number(64))) / 1e6
      let lon = Double(Int32(bitPattern: number(68))) / 1e6
      let seen = number(72) == 0 ? number(76) : number(72)
      let path = data[i+81]
      guard abs(lat) <= 90, abs(lon) <= 180,
            path == 255 || (path >> 6 < 3 && Int(path & 63) * (1 + Int(path >> 6)) <= 24) else { continue }
      let frame = ContactFrame(publicKey: key, type: type, flags: 0, outPathLength: path,
        outPath: Data(data[i+82..<i+106]) + Data(repeating: 0, count: 40),
        name: name, lastAdvertTimestamp: number(76), latitude: lat, longitude: lon, lastModified: seen)
      entries.append((frame, Date(timeIntervalSince1970: Double(seen))))
    }
    guard scope.isCurrent else { throw CancellationError() }
    _ = try batchUpsertDiscoveredNodes(radioID: scope.radioID, entries: entries)
  }
}
