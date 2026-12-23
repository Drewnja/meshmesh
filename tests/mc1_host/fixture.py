import asyncio
import json
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parents[2] / 'tools'))
from m9_mc1 import export

own, peer = '11' * 8, '22' * 8
status = dict(node=own, public_key=own * 4, name='Demo', version='0.33.0')
entry = dict(chat=peer, count=4, peer=peer * 4, name='Hill')


async def request(cmd):
    if cmd == 'status':
        return json.dumps(status)
    if cmd == 'archive chats':
        return json.dumps([entry, dict(chat='ALL', count=50)])
    assert cmd == f'archive {peer} 4 4'
    rows = []
    for i, body in enumerate(['Ответ', 'Received', 'No ACK', 'From phone']):
        rows.append(dict(index=i, protocol=2, outgoing=i != 1, source=peer if i == 1 else own,
                         destination=own if i == 1 else peer, session=1750000000 + i,
                         time=1750000000 + i, sent_stamp=1750000000 + i, id=i + 1,
                         status=[3, 0, 4, 3][i], app=i == 3, text=body))
    return json.dumps(dict(chat=peer, total=4, first=0, messages=rows))


target = Path(sys.argv[1])
assert asyncio.run(export(request, target)) == (3, 1)
assert target.stat().st_mode & 0o777 == 0o600


async def damaged(cmd):
    value = json.loads(await request(cmd))
    if cmd.startswith('archive ') and cmd != 'archive chats':
        value['messages'].pop(1)
    return json.dumps(value)


original = target.read_bytes()
try:
    asyncio.run(export(damaged, target))
except RuntimeError:
    assert target.read_bytes() == original
else:
    raise AssertionError('Incomplete archive accepted')

try:
    asyncio.run(export(request, target))
except RuntimeError as error:
    assert 'already exists' in str(error) and target.read_bytes() == original
else:
    raise AssertionError('Replaced an existing backup')
