#!/usr/bin/env python3
"""MeshMesh BLE client; macOS asks for the PIN displayed on the device."""
import argparse
import asyncio
import json
import os
import re
import tempfile
from pathlib import Path
from bleak import BleakClient, BleakScanner
from bleak.exc import BleakError

NUS = '6e400001-b5a3-f393-e0a9-e50e24dcca9e'
SERVICE = '7a9e0001-98bd-4d56-89a8-c4eab4179010'
RX = '7a9e0002-98bd-4d56-89a8-c4eab4179010'
TX = '7a9e0003-98bd-4d56-89a8-c4eab4179010'

def pairing_pending(error):
    # Bleak 3 exposes the ATT status. Older CoreBluetooth backends only supplied text.
    code = getattr(error, 'code', None)
    if code is not None:
        return code in (0x05, 0x0F)
    reason = str(error).lower()
    return 'is insufficient' in reason or 'insufficient authentication' in reason or 'insufficient encryption' in reason


async def export_archive(request, target):
    """Stream a fixed range from each conversation. Never publish a partial export."""
    async def read(command):
        try:
            return json.loads(await request(command))
        except (json.JSONDecodeError, UnicodeError):
            raise RuntimeError('Invalid archive reply. Check SD availability and BLE link.') from None

    chats = await read('archive chats')
    if not isinstance(chats, list):
        raise RuntimeError('Invalid archive catalogue')
    target.parent.mkdir(parents=True, exist_ok=True)
    total = 0
    seen = set()
    with tempfile.NamedTemporaryFile(dir=target.parent, mode='w', encoding='utf-8', delete=False) as out:
        try:
            for entry in chats:
                chat, count = entry['chat'], entry['count']
                if not re.fullmatch(r'ALL|[0-9A-F]{12,16}', chat) or chat in seen or not isinstance(count, int) or count < 0:
                    raise RuntimeError('Invalid archive entry')
                seen.add(chat)
                for first in range(0, count, 16):
                    end = min(first + 16, count)
                    page = await read(f'archive {chat} {end} {end-first}')
                    if (page['chat'] != chat or page['first'] != first or page['total'] < count or
                            [row['index'] for row in page['messages']] != list(range(first, end))):
                        raise RuntimeError('Missing or changed archive records. Previous export preserved.')
                    for row in page['messages']:
                        out.write(json.dumps({'chat': chat, 'message': row}, ensure_ascii=False) + '\n')
                    total += end - first
            out.flush()
            os.fsync(out.fileno())
            out.close()
            os.replace(out.name, target)
        finally:
            Path(out.name).unlink(missing_ok=True)
    return total

async def run(args):
    # macOS may cache the name of the previous firmware; match advertisement data.
    def match(device, advertisement):
        name = advertisement.local_name or ''
        candidate = (advertisement.manufacturer_data.get(0xFFFF, b'').startswith(b'MM')
                     or SERVICE in advertisement.service_uuids
                     or (NUS in advertisement.service_uuids and name.startswith('MeshCore-')))
        return candidate and args.node.upper() in name.upper()
    device = await BleakScanner.find_device_by_filter(match, timeout=15)
    if device is None:
        raise RuntimeError('MeshMesh BLE advertisement not found; enable BLE on the device')
    response = asyncio.get_running_loop().create_future()
    data = bytearray()
    def received(_, fragment):
        data.extend(fragment)
        if b'\n' in data and not response.done():
            response.set_result(bytes(data).split(b'\n', 1)[0].decode('utf-8'))
    async with BleakClient(device, timeout=30) as client:
        if client.services.get_service(SERVICE) is None:
            raise RuntimeError('This MeshCore node does not expose the MeshMesh service')
        print('Connected; enter the device PIN if macOS asks to pair.', flush=True)
        # CoreBluetooth initiates pairing on a protected read. A write can fail
        # immediately while the security procedure from subscription is pending.
        deadline = asyncio.get_running_loop().time() + 100
        while True:
            try:
                await client.read_gatt_char(TX)
                break
            except (TimeoutError, BleakError) as error:
                # ESP32 (NimBLE) answers insufficient encryption, nRF52 (SoftDevice) insufficient authentication.
                if isinstance(error, BleakError) and not pairing_pending(error):
                    raise
                if asyncio.get_running_loop().time() >= deadline:
                    raise TimeoutError('Pairing did not finish; enter the device PIN and retry') from error
                await asyncio.sleep(1)
        await client.start_notify(TX, received)
        async def request(command):
            nonlocal response
            data.clear()
            response = asyncio.get_running_loop().create_future()
            encoded = command.encode('utf-8')
            if len(encoded) > 255:
                raise ValueError('BLE command exceeds 255 UTF-8 bytes')
            await asyncio.wait_for(client.write_gatt_char(RX, encoded, response=True), 100)
            return await asyncio.wait_for(response, 120 if command.startswith('archive ') else 45)

        if args.command == 'mc1-export':
            from m9_mc1 import export
            if not args.output or args.output.suffix != '.mc1backup':
                raise RuntimeError('mc1-export requires --output FILE.mc1backup')
            if args.output.exists():
                raise RuntimeError('Backup already exists. Choose a new filename.')
            try:
                count, skipped = await export(request, args.output)
            except (TypeError, KeyError, ValueError, OverflowError):
                raise RuntimeError('Invalid M9 metadata. Check firmware and archive.') from None
            print(f'Saved {count} direct messages. Skipped {skipped} channels, rooms or unknown contacts.')
            return
        if args.command == 'archive-export':
            if not args.output:
                raise RuntimeError('archive-export requires --output FILE')
            count = await export_archive(request, args.output)
            print(f'Saved {count} messages')
            return
        value = await request(args.command)
        if args.output:
            args.output.parent.mkdir(parents=True, exist_ok=True)
            args.output.touch(mode=0o600, exist_ok=True)
            args.output.chmod(0o600)
            args.output.write_text(value + '\n')
            print(f'Saved {args.output}')
        else:
            try:
                print(json.dumps(json.loads(value), ensure_ascii=False, indent=2))
            except json.JSONDecodeError:
                print(value)

def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--node', default='AD4F7C', help='Part of the BLE name: the node name (MeshCore-<name>) or, before 0.9.0, the six hex digits of "MeshMesh XXXXXX"')
    parser.add_argument('--output', type=Path)
    parser.add_argument('command', nargs='?', default='status')
    try:
        asyncio.run(run(parser.parse_args()))
    except (BleakError, OSError, RuntimeError) as error:
        raise SystemExit('BLE: ' + str(error)) from None

if __name__ == '__main__':
    main()
