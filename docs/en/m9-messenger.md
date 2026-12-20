# ThinkNode M9 chats and maps

Press **/** in the chat list to search names and history. Latin input also matches transliterated Cyrillic text. Press **OK** to open a result in context.

Press **OK** with an empty composer to open a channel or contact card. Settings inherits channel and device rules. Choose all notifications, mentions only, mute, or a pause of 2, 6, 8 or 24 hours. A pause requires a clock and restores the previous mode when it expires. Rules live in LittleFS on the device. Phone notifications are independent. Individual chats retain their unread counts.

Press **Up** to select a message. **Up/Down** scroll through long text before moving to the next message. **Back** returns to the latest messages. Arrivals stay unread while you browse history.

**OK** opens details including time, route and available RSSI and SNR. For an incoming message, **Left/Right** choose an emoji and **OK** queues the reaction immediately. **R** prepares a quoted reply. Channels and direct chats use the [MeshCore One text format](https://github.com/Avi0n/MeshCoreOne/blob/main/docs/Reactions.md). Reaction counts appear below the message. M9 saves the sender timestamp to match reactions to new outgoing messages. Older outgoing records lack this field. Room posts and self-reactions are unsupported.

The **folded map** key on the right below the display opens the selected message’s route, or the latest one without a selection. **Up/Down** browse hops including unknown hashes, ambiguous matches and nodes without positions. When at least one other node has coordinates, **OK** switches between the diagram and map. Dashes mark gaps in the route. **N/P** cycle through located stops and **F** fits the route. **Back** returns to chat.

In a draft, **Left/Right** move the cursor. **Right** at the end toggles the last letter’s case. Double space switches layouts. Type `:fire:` for 🔥. After `@` and a name prefix, the advert key completes the first matching name.

On the map, **I** zooms out and **O** zooms in without Sym. Arrows pan. **M** opens tools, **W** opens connections, **P** cycles located nodes and **G** opens the [group map](groupmap.md). Saving a view requires all visible tiles on SD. Press **A** for the radio atlas and **OK** to pick points. The current position supplies the start when available. Press **A** or **B** to pick again. Arrows select an antenna, **I/O** or **−/+** adjust height and **OK** switches between profile and map. Predictions require [elevation tiles](maps-format.md). RX points show independent Wardrive observations.

In MeshGazette, **C** selects channels. **Left/Right** browse up to seven local editions. **Up/Down** select stories or network statistics. **OK** opens the original message if it remains in history.
