"""One paired session, two conversations, a page boundary and a damaged reply."""
import asyncio
import json
import sys
import tempfile
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parents[1] / 'tools'))
from ble_device import export_archive, pairing_pending
from bleak.exc import BleakError


async def test():
    assert pairing_pending(BleakError('Encryption is insufficient'))
    assert not pairing_pending(BleakError('Disconnected'))
    class AttFailure(BleakError):
        def __init__(self, code):
            super().__init__('ATT error')
            self.code = code
    assert pairing_pending(AttFailure(5)) and pairing_pending(AttFailure(15))
    assert not pairing_pending(AttFailure(2))  # read not permitted
    counts = {'ALL': 17, 'ABCDEF012345': 3}
    damaged = False

    async def request(command):
        if command == 'archive chats':
            return json.dumps([dict(chat=k, count=n) for k, n in counts.items()])
        _, chat, end, size = command.split()
        first = int(end) - int(size)
        rows = [dict(index=i, outgoing=bool(i % 2), text='Привет') for i in range(first, int(end))]
        if damaged and first:
            rows.pop()
        return json.dumps(dict(chat=chat, total=counts[chat], first=first, messages=rows))

    with tempfile.TemporaryDirectory() as root:
        path = Path(root) / 'messages.jsonl'
        assert await export_archive(request, path) == 20
        assert path.stat().st_mode & 0o777 == 0o600
        data = path.read_bytes()
        rows = [json.loads(line) for line in data.splitlines()]
        assert rows[16]['message']['index'] == 16 and rows[17]['chat'] != rows[16]['chat']
        assert rows[1]['message']['outgoing'] and rows[0]['message']['text'] == 'Привет'
        damaged = True
        try:
            await export_archive(request, path)
        except RuntimeError:
            assert path.read_bytes() == data and list(path.parent.iterdir()) == [path]
        else:
            raise AssertionError('Missing record accepted')


if __name__ == '__main__':
    asyncio.run(test())
    print('BLE archive export passed')
