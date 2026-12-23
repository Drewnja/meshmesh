
// Appended to M9DirectTests.swift in the temporary MC1 test target.
private actor ReplaySD {
  let directory: URL
  var args = ""
  var blocks = [Data]()
  var requests = [String]()
  var interrupt = true
  var damaged = true
  init(_ directory: URL) { self.directory = directory }
  func exchange(_ command: Data) throws -> Data {
    let seq = command[7..<11].withUnsafeBytes { Int(UInt32(littleEndian: $0.loadUnaligned(as: UInt32.self))) }
    if seq == 0 {
      args = String(decoding: command.dropFirst(11), as: UTF8.self)
      requests.append(args)
      let broken = damaged && args.hasSuffix(" 48 16")
      if broken { damaged = false }
      let file = try Data(contentsOf: directory.appendingPathComponent(args + (broken ? ".bad" : "")))
      blocks.removeAll()
      var offset = 0
      while offset < file.count {
        let n = Int(file[offset])
        offset += 1
        blocks.append(file.subdata(in: offset..<offset+n))
        offset += n
      }
    }
    if interrupt && args.hasSuffix(" 32 16") && seq == 2 {
      interrupt = false
      throw CancellationError()
    }
    var raw = blocks[seq]
    raw.replaceSubrange(3..<7, with: command[3..<7])
    guard case let .m9Archive(frame) = PacketParser.parse(raw) else { throw M9Archive.Failure.invalid }
    return frame
  }
}

@Test func m9ArchiveRoundTripSD() async throws {
  let env = ProcessInfo.processInfo.environment
  let directory = URL(fileURLWithPath: try #require(env["M9_PAGES"]))
  let path = try #require(env["M9_FIXTURE"])
  let envelope = try parseBackup(data: Data(contentsOf: URL(fileURLWithPath: path)))
  let store = try PersistenceStore(modelContainer: PersistenceStore.createContainer(inMemory: true))
  var device = try #require(envelope.devices.first)
  let radio = UUID()
  device.radioID = radio
  device.publicKey = Data([0,0,161,178,195,212,229,246]) + Data(repeating: 17, count: 24)
  try await store.saveDevice(device)
  let encoded = try JSONEncoder().encode(try #require(envelope.contacts.first))
  var fields = try #require(try JSONSerialization.jsonObject(with: encoded) as? [String: Any])
  fields["radioID"] = radio.uuidString
  let key = Data([0,0,17,17,34,34,51,51]) + Data(repeating: 0, count: 24)
  fields["publicKey"] = key.base64EncodedString()
  let peer = try JSONDecoder().decode(ContactDTO.self, from: JSONSerialization.data(withJSONObject: fields))
  try await store.saveContact(peer)
  let channel = ChannelDTO(id: UUID(), radioID: radio, index: 0, name: "Public",
    secret: ChannelService.publicChannelSecret, isEnabled: true, lastMessageDate: nil, unreadCount: 0)
  try await store.saveChannel(channel)
  defer {
    for id in [peer.id, channel.id] {
      UserDefaults.standard.removeObject(forKey: "meshmesh.archive.1.\(radio).\(id)")
    }
  }
  let info = try Data(contentsOf: directory.appendingPathComponent("frame.info"))
  guard case let .deviceInfo(board) = PacketParser.parse(info) else {
    Issue.record("Missing board identity")
    return
  }
  #expect(board.model == "ThinkNode M9" && board.version.hasPrefix("MeshMesh "))
  let sd = ReplaySD(directory)
  func sync() async throws {
    let scope = try #require(try await store.captureReceiveScope(radioID: radio, link: .init()))
    try await M9Archive.run(store: store, scope: scope, exchange: { try await sd.exchange($0) }, changed: {})
  }
  do {
    try await sync()
    Issue.record("Missed connection loss")
  } catch is CancellationError {}
  #expect(try await store.fetchMessages(contactID: peer.id).count == 16)
  try await sync()
  let partial = try await store.fetchMessages(contactID: peer.id, limit: 100)
  #expect(partial.count == 80 && partial.contains { $0.text == "out 80" })
  try await sync()
  let requested = await sd.requests
  #expect(requested.filter { $0.hasSuffix(" 16 16") }.count == 1)
  #expect(requested.filter { $0.hasSuffix(" 32 16") }.count == 2)
  #expect(requested.filter { $0.hasSuffix(" 48 16") }.count == 2)
  let rows = try await store.fetchMessages(contactID: peer.id, limit: 100)
  #expect(rows.count == 81 && rows.allSatisfy { $0.isRead })
  #expect(rows.filter { $0.direction == .outgoing && $0.status == .delivered }.count == 41)
  #expect(rows.contains { $0.text == "вход 1" })
  let group = try await store.fetchMessages(radioID: radio, channelIndex: 0)
  #expect(group.count == 1 && group.first?.text == "public text")
  // Even losing the entire checkpoint must not duplicate conversations.
  for id in [peer.id, channel.id] {
    UserDefaults.standard.removeObject(forKey: "meshmesh.archive.1.\(radio).\(id)")
  }
  try await sync()
  #expect(try await store.fetchMessages(contactID: peer.id, limit: 100).count == 81)
  #expect(try await store.fetchMessages(radioID: radio, channelIndex: 0).count == 1)
}

@Test func m9ArchiveRoundTripNodes() async throws {
  let env = ProcessInfo.processInfo.environment
  let root = URL(fileURLWithPath: try #require(env["M9_PAGES"]))
  let path = try #require(env["M9_FIXTURE"])
  let envelope = try parseBackup(data: Data(contentsOf: URL(fileURLWithPath: path)))
  let store = try PersistenceStore(modelContainer: PersistenceStore.createContainer(inMemory: true))
  var device = try #require(envelope.devices.first)
  device.radioID = UUID()
  try await store.saveDevice(device)
  let scope = try #require(try await store.captureReceiveScope(radioID: device.radioID, link: .init()))
  let catalog = try Data(contentsOf: root.appendingPathComponent("catalog"))
  for _ in 0..<2 { try await store.importM9Nodes(catalog, scope: scope) }
  let nodes = try await store.fetchDiscoveredNodes(radioID: device.radioID)
  #expect(nodes.count == 32)
  #expect(nodes.allSatisfy { $0.publicKey.count == 32 && $0.latitude > 0 && $0.longitude > 0 })
  #expect(nodes.contains { $0.publicKey == catalog.subdata(in: 12..<44) })
  #expect(try await store.fetchContacts(radioID: device.radioID).isEmpty)
}

@Test func m9ArchiveRoundTripAfterBackup() async throws {
  let path = try #require(ProcessInfo.processInfo.environment["M9_FIXTURE"])
  let envelope = try parseBackup(data: Data(contentsOf: URL(fileURLWithPath: path)))
  let store = try PersistenceStore(modelContainer: PersistenceStore.createContainer(inMemory: true))
  _ = try await AppBackupService().importBackup(envelope: envelope, into: store)
  let device = try #require(try await store.fetchDevice(publicKey: Data(repeating: 17, count: 32)))
  let peer = try #require(try await store.fetchContact(radioID: device.radioID, publicKey: Data(repeating: 34, count: 32)))
  let scope = try #require(try await store.captureReceiveScope(radioID: device.radioID, link: .init()))
  let chat = String(repeating: "22", count: 8)
  let copy = M9Archive.Row(index: 0, status: 0, protocol: 2, source: chat,
    destination: String(repeating: "11", count: 8), name: "Hill", text: "Received", outgoing: false,
    app: nil, session: 1750000001, time: 1750000001, sent_stamp: nil)
  let page = M9Archive.Page(chat: chat, total: 1, first: 0, messages: [copy])
  #expect(try await !store.importM9Page(page, target: .direct(peer), scope: scope))
  #expect(try await store.fetchMessages(contactID: peer.id).count == 3)
}
