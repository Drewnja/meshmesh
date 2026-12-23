import Foundation
@testable import MC1Services
import Testing

@Test func m9ArchiveRoundTrip() async throws {
  let path = try #require(ProcessInfo.processInfo.environment["M9_FIXTURE"])
  let envelope = try parseBackup(data: Data(contentsOf: URL(fileURLWithPath: path)))
  let store = try PersistenceStore(modelContainer: PersistenceStore.createContainer(inMemory: true))
  var device = try #require(envelope.devices.first)
  device.radioID = UUID()
  device.nodeName = "Local"
  try await store.saveDevice(device)
  let imported = try #require(envelope.contacts.first)
  let encoded = try JSONEncoder().encode(imported)
  var fields = try #require(try JSONSerialization.jsonObject(with: encoded) as? [String: Any])
  fields["id"] = UUID().uuidString
  fields["radioID"] = device.radioID.uuidString
  fields["isFavorite"] = true
  let existing = try JSONDecoder().decode(ContactDTO.self, from: JSONSerialization.data(withJSONObject: fields))
  try await store.saveContact(existing)
  let service = AppBackupService()
  for _ in 0..<2 {
    _ = try await service.importBackup(envelope: envelope, into: store)
  }
  let peer = try #require(try await store.fetchContact(radioID: device.radioID, publicKey: Data(repeating: 34, count: 32)))
  #expect(peer.id == existing.id && peer.isFavorite)
  #expect(try await store.fetchDevice(radioID: device.radioID)?.nodeName == "Local")
  let rows = try await store.fetchMessages(contactID: peer.id)
  #expect(rows.count == 3)
  #expect(rows.allSatisfy { $0.isRead && $0.radioID == device.radioID })
  #expect(rows.contains { $0.text == "Ответ" && $0.direction == .outgoing && $0.status == .delivered })
  #expect(rows.contains { $0.text == "No ACK" && $0.direction == .outgoing && $0.status == .failed })
  #expect(rows.contains { $0.text == "Received" && $0.direction == .incoming })
  let incoming = try #require(rows.first { $0.direction == .incoming })
  #expect(incoming.senderKeyPrefix == peer.publicKey.prefix(6))
  #expect(incoming.senderTimestamp == 1750000001)
  #expect(peer.unreadCount == 0)
}
