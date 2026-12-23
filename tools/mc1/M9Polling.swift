
extension MessagePollingService {
  func startM9History(radio: UUID, coordinator: SyncCoordinator) async {
    guard let store = dataStore as? PersistenceStore,
          let connection = session as? MeshCoreSession,
          let device = try? await store.fetchDevice(radioID: radio),
          device.manufacturerName == "ThinkNode M9", device.firmwareVersionString.hasPrefix("MeshMesh "),
          let scope = try? await store.captureReceiveScope(radioID: radio, link: receiveLifetime),
          currentRadioID == radio, scope.isCurrent else { return }
    m9Task?.cancel()
    m9Task = Task(priority: .utility) { [weak coordinator] in
      let exchange: M9Archive.Exchange = { command in
        try await connection.sendAndWait(command, matching: { event -> Data? in
          guard case let .m9Archive(frame) = event,
                frame.prefix(11) == command.prefix(11) else { return nil }
          return frame
        }, timeout: 4)
      }
      do {
        try await M9Archive.run(store: store, scope: scope, exchange: exchange) { [weak coordinator] in
          await coordinator?.notifyConversationsChanged(scope: scope)
        }
      } catch is CancellationError {
        return
      } catch {
        logger.warning("M9 history exchange stopped. Will resume at next sync.")
      }
      guard scope.isCurrent, !Task.isCancelled else { return }
      do {
        try await M9Archive.nodes(store: store, scope: scope, exchange: exchange)
      } catch is CancellationError {
        return
      } catch {
        logger.warning("M9 node exchange stopped. Will resume at next sync.")
      }
    }
  }
}
