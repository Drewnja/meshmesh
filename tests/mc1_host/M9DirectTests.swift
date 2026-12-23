import Foundation
import MeshCore
@testable import MC1Services
import Testing

@Test func m9ArchiveRoundTripLive() async throws {
  let env = ProcessInfo.processInfo.environment
  let path = try #require(env["M9_FIXTURE"])
  let envelope = try parseBackup(data: Data(contentsOf: URL(fileURLWithPath: path)))
  let framePath = try #require(env["M9_FRAME_PATH"])
  let frame = try Data(contentsOf: URL(fileURLWithPath: framePath))
  let hello = PacketBuilder.appStart(clientId: "MeshCore-Swift")
  #expect(hello.count == 13 && hello.suffix(5) == Data("M9DM1".utf8))
  guard case let .contactMessageReceived(message) = PacketParser.parse(frame) else {
    Issue.record("Firmware frame rejected")
    return
  }
  for bad in [frame.prefix(16), frame + Data(repeating: 1, count: 176), frame + Data([0xff])] {
    if case .parseFailure = PacketParser.parse(bad) { continue }
    Issue.record("Malformed frame accepted")
  }
  let store = try PersistenceStore(modelContainer: PersistenceStore.createContainer(inMemory: true))
  let device = try #require(envelope.devices.first)
  let peer = try #require(envelope.contacts.first)
  try await store.saveDevice(device)
  let link = ReceiveScope.Lifetime()
  let scope = try #require(try await store.captureReceiveScope(radioID: device.radioID, link: link))
  #expect(try await store.importM9Direct(message, scope: scope) == nil)
  try await store.saveContact(peer)
  var failed = frame
  failed[3] = 4
  guard case let .contactMessageReceived(noAck) = PacketParser.parse(failed) else {
    Issue.record("Missing failure frame")
    return
  }
  #expect(try await store.importM9Direct(noAck, scope: scope)?.0.status == .failed)
  let saved = try #require(try await store.importM9Direct(message, scope: scope)?.0)
  #expect(saved.direction == .outgoing && saved.status == .delivered && saved.isRead)
  #expect(saved.id == envelope.messages.first?.id)
  #expect(try await store.importM9Direct(noAck, scope: scope) == nil)
  #expect(try await store.importM9Direct(message, scope: scope) == nil)
  _ = try await AppBackupService().importBackup(envelope: envelope, into: store)
  #expect(try await store.fetchMessages(contactID: peer.id).count == 3)
  link.retire()
  guard case let .contactMessageReceived(other) = PacketParser.parse(frame + Data([33])) else {
    Issue.record("Invalid message")
    return
  }
  #expect(try await store.importM9Direct(other, scope: scope) == nil)
}
