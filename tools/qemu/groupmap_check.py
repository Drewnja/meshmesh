#!/usr/bin/env python3
"""Exercise map objects via channel text packets, including stale replays."""
import argparse
import json
import signal
import sys
import time
from mesh_check import Console, until, Mesh, DEFAULT_QEMU


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--base-port', type=int, default=22400)
    args = parser.parse_args()
    signal.signal(signal.SIGTERM, lambda *_: sys.exit(0))
    mesh = Mesh(3, args.base_port, DEFAULT_QEMU, fresh=True)
    nodes = []
    try:
        for i in range(3):
            nodes.append(Console(args.base_port+i))
        for n in nodes:
            n.ready()
        initial = [n.command('status') for n in nodes]
        for i, n in enumerate(nodes):
            n.command('clock '+json.dumps({'unix': int(time.time())}))
            until(lambda: n.command('set '+json.dumps({'name': chr(65+i), 'relay': False, 'net_auto': False})))
        a, b, c = nodes

        def send(**params):
            def attempt():
                try:
                    return a.command('groupmap '+json.dumps(dict(channel=0, **params)))
                except RuntimeError as err:
                    if 'ERR busy' not in str(err):
                        raise
            until(attempt)

        def items(n):
            return n.command('groupmap')['items']

        def match(label, version):
            for n in nodes:
                rows = items(n)
                assert len(rows) <= 1
                if not rows or rows[0]['label'] != label or rows[0]['version'] != version:
                    return False
                assert rows[0]['points'] == [[120, 340]]
            return True

        send(kind=0, lat=120, lon=340, label='Base')
        until(lambda: match('Base', 1))
        obj = items(a)[0]['id']
        wire = next(m['text'] for m in a.command('messages') if '[mm1:' in m['text'])
        print('PASS pin on A/B/C', flush=True)

        def replay():
            rx = c.command('status')['rx']
            until(lambda: b.command('send ALL '+wire))
            until(lambda: c.command('status')['rx'] > rx)
            until(lambda: any(m['text'] == wire and m.get('name') == 'B' for m in c.command('messages')))
        replay()
        assert match('Base', 1)
        send(id=obj, label='База')
        until(lambda: match('База', 2))
        print('PASS repeat and edit', flush=True)
        # Request a real re-broadcast, observe A queue the current revision,
        # then wait for the corresponding radio TX before testing the delete.
        revision = next(m['text'] for m in a.command('messages') if 'База' in m['text'])
        tx = a.command('status')['tx']
        until(lambda: c.command('groupmap {"channel":0,"sync":true}'))
        until(lambda: sum(m['text'] == revision and m['outgoing'] for m in a.command('messages')) >= 2)
        until(lambda: a.command('status')['tx'] > tx)
        assert match('База', 2)
        print('PASS requested resync without duplication', flush=True)
        send(id=obj, delete=True)
        until(lambda: all(not items(n) for n in nodes))
        replay()
        assert all(not items(n) for n in nodes)
        for i, n in enumerate(nodes):
            s = n.command('status')
            assert s['boot'] == initial[i]['boot'] and s['diagnostic_rx'] == 0
            assert s['radio_virtual'] and s['rx'] > initial[i]['rx']
        print('PASS delete and stale replay, no reboots or diagnostic injection', flush=True)
        # Allow the coalesced LittleFS save before an intentional restart.
        up = c.command('status')['uptime']
        until(lambda: c.command('status')['uptime'] >= up+4)
        assert c.command('status')['storage']
        c.command('restart')
        c.ready()
        c.command('clock '+json.dumps({'unix': int(time.time())}))
        assert c.command('status')['boot'] != initial[2]['boot']
        replay()
        assert not items(c), 'old packet resurrected a deleted pin after reboot'
        print('PASS persisted tombstone after intentional reboot')
    finally:
        for n in nodes:
            n.sock.close()
        mesh.close()


if __name__ == '__main__':
    main()
