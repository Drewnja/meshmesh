#!/usr/bin/env python3
"""Transfer a file over the M9 USB console while the Files app is open."""
import argparse
import base64
import json
from pathlib import Path
from device import command, connect
from ports import M9_PORT


def request(dev, op, **args):
    body = json.dumps(dict(op=op, **args), ensure_ascii=False, separators=(',', ':'))
    if len(body.encode()) > 1016:
        raise ValueError('USB request too long')
    reply = json.loads(command(dev, 'files ' + body))
    if 'error' in reply:
        raise RuntimeError(reply['error'])
    return reply


def upload(dev, local, path):
    with local.open('rb') as f:
        token = request(dev, 'begin', path=path, size=local.stat().st_size)['token']
        try:
            while True:
                offset = f.tell()
                data = f.read(576)
                if not data:
                    break
                request(dev, 'append', token=token, offset=offset, data=base64.b64encode(data).decode())
            request(dev, 'finish', token=token)
        except BaseException:
            try:
                request(dev, 'cancel', token=token)
            except Exception:
                pass  # The device expires incomplete transfers independently.
            raise


def download(dev, path, local):
    with local.open('xb') as f:
        try:
            args = {}
            while True:
                reply = request(dev, 'read', path=path, offset=f.tell(), **args)
                args['revision'] = reply['revision']
                block = base64.b64decode(reply['data'], validate=True)
                f.write(block)
                if f.tell() == reply['size']:
                    break
                if not block or f.tell() > reply['size']:
                    raise ValueError('Incomplete file')
        except BaseException:
            local.unlink()
            raise


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--port', default=M9_PORT)
    commands = parser.add_subparsers(dest='operation', required=True)
    commands.add_parser('ls').add_argument('path', nargs='?', default='/')
    put = commands.add_parser('put')
    put.add_argument('local', type=Path)
    put.add_argument('path')
    get = commands.add_parser('get')
    get.add_argument('path')
    get.add_argument('local', type=Path)
    args = parser.parse_args()
    with connect(args.port) as dev:
        if json.loads(command(dev, 'status'))['board'] != 'm9':
            raise SystemExit('Not a ThinkNode M9')
        if args.operation == 'put':
            upload(dev, args.local, args.path)
        elif args.operation == 'get':
            download(dev, args.path, args.local)
        else:
            offset = 0
            while True:
                page = request(dev, 'list', path=args.path, offset=offset)
                for item in page['items']:
                    print('DIR' if item['dir'] else item['size'], item['name'])
                if not page['more']:
                    break
                offset += len(page['items'])


if __name__ == '__main__':
    main()
