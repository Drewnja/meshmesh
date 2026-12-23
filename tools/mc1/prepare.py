"""Install opt-in M9 direct-message support into a clean, local MC1 checkout."""
import subprocess
import sys
from pathlib import Path

REV = 'afbd9d9a08e1484a87087f64da26ab54115239b9'


def prepare(root):
    def git(*args):
        return subprocess.check_output(['git', '-C', root, *args], text=True).strip()

    if git('rev-parse', 'HEAD') != REV or git('status', '--porcelain'):
        raise SystemExit(f'Expected a clean MeshCoreOne checkout at {REV}')
    protocol = root / 'MeshCore/Sources/MeshCore/Protocol'
    services = root / 'MC1Services/Sources/MC1Services'
    changes = {services / 'Services/M9Direct.swift': Path(__file__).with_name('M9Direct.swift').read_text()}

    def edit(path, anchor, new):
        original = path.read_text()
        if original.count(anchor) != 1:
            raise SystemExit(f'Unexpected source in {path}')
        changes[path] = original.replace(anchor, new)

    edit(protocol / 'PacketBuilder.swift', 'let truncatedId = String(clientId.prefix(5))',
         'let truncatedId = clientId == "MeshCore-Swift" ? "M9DM1" : String(clientId.prefix(5))')
    changes[services / 'Services/M9Archive.swift'] = Path(__file__).with_name('M9Archive.swift').read_text()
    anchor = '  case binaryResponse(tag: Data, data: Data)'
    edit(protocol.parent / 'Events/MeshEvent.swift', anchor, anchor + '\n  case m9Archive(Data)')
    anchor = '  public static let maxDiscoveredNodes = 1000'
    edit(services / 'Services/PersistenceStore.swift', anchor, anchor.replace('1000', '8192'))
    anchor = '  private static let publicChannelSecret = Data(['
    edit(services / 'Services/ChannelService.swift', anchor, anchor.replace('private ', ''))
    anchor = '  func savedDirectMessage(_ incoming: MessageDTO, timestamp: UInt32, body: Data)'
    edit(services / 'Services/PersistenceStore+DirectMessageReceive.swift', anchor, '}\n\nextension PersistenceStore {\n' + anchor)
    polling = services / 'Services/MessagePollingService.swift'
    anchor = '  private func stopEventMonitoring() async {'
    edit(polling, anchor, '  private var m9Task: Task<Void, Never>?\n' + anchor +
         '\n    m9Task?.cancel()\n    m9Task = nil')
    changes[polling] += Path(__file__).with_name('M9Polling.swift').read_text()
    anchor = '      await setLastSyncDate(Date())'
    edit(services / 'Sync/SyncCoordinator+Sync.swift', anchor, anchor + '''
      if let polling = messagePollingService as? MessagePollingService {
        await polling.startM9History(radio: radioID, coordinator: self)
      }''')
    anchor = '    guard let code = ResponseCode(rawValue: firstByte) else {'
    edit(protocol / 'PacketParser.swift', anchor, '''    if firstByte == 0x7c {
      let frame = Data(data)
      guard (12...176).contains(frame.count), frame[1] == 77, frame[2] == 57 else {
        return .parseFailure(data: data, reason: "Invalid M9 archive frame")
      }
      return .m9Archive(frame)
    }
    if firstByte == 0x7d {
      let frame = Data(data)
      guard (17...176).contains(frame.count), frame[1] == 77, frame[2] == 57,
            frame[3] == 3 || frame[3] == 4, frame.readUInt32LE(at: 12) != 0,
            let body = String(data: frame.dropFirst(16), encoding: .utf8), !body.utf8.contains(0)
      else { return .parseFailure(data: data, reason: "Invalid M9 copy") }
      return .contactMessageReceived(MeshCore.ContactMessage(
        senderPublicKeyPrefix: Data(frame[4..<12]), pathLength: 255, textType: 0xfd,
        senderTimestamp: Date(timeIntervalSince1970: Double(frame.readUInt32LE(at: 12))),
        signature: Data([frame[3]]), text: body, snr: nil))
    }
''' + anchor)
    anchor = '      await handleIncomingMessage(\n        kind: .direct(message, contact: contact),'
    edit(services / 'Sync/SyncCoordinator+MessageHandlers.swift', anchor, '''      if message.textType == 0xfd && message.senderPublicKeyPrefix.count == 8 {
        guard let store = dependencies.dataStore as? PersistenceStore,
              let (copy, peer) = try? await store.importM9Direct(message, scope: scope),
              scope.isCurrent else { return }
        dataEventBroadcaster.yield(.directMessageReceived(message: copy, contact: peer, scope: scope))
        await notifyConversationsChanged(scope: scope)
        return
      }
''' + anchor)
    anchor = '      admitIncomingMessage(message, isChannelMessage: false)'
    edit(root / 'MC1/Views/Chats/ViewModel/ChatViewModel+EventStream.swift', anchor, '''      if message.direction == .outgoing {
        appendMessageIfNew(message)
        timeline.enqueueReload(messageID: message.id)
        return
      }
''' + anchor)
    for path, content in changes.items():
        path.write_text(content)


if __name__ == '__main__':
    prepare(Path(sys.argv[1]).resolve())
