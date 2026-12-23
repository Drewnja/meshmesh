"""Private, additive MeshCore One backup of M9 direct conversations.

The app remaps radios and contacts by public key. Outgoing deduplication
uses a UUID, so make that identity stable across repeated archive reads.
"""
import base64
import hashlib
import json
import os
import re
import tempfile
import time
import uuid
import zlib
from pathlib import Path


def identity(*fields):
    return str(uuid.uuid5(uuid.NAMESPACE_URL, 'meshmesh:m9:' + ':'.join(map(str, fields))))


def public_key(value, identifier):
    if not re.fullmatch(r'[0-9A-F]{12,16}', identifier) or not re.fullmatch(r'[0-9A-Fa-f]{64}', value):
        raise ValueError('Invalid M9 contact identity')
    key = bytes.fromhex(value)
    if len(key) != 32 or not any(key) or int.from_bytes(key[:8], 'big') != int(identifier, 16):
        raise ValueError('Public key does not match the archive identity')
    return base64.b64encode(key).decode('ascii')


def envelope(status):
    key = public_key(status['public_key'], status['node'])
    radio = identity(key)
    # A device record is needed for public-key matching. Existing local
    # device settings win on import. Do not copy PINs or location.
    device = dict(id=identity(radio, 'device'), radioID=radio, publicKey=key,
                  nodeName=status['name'], firmwareVersion=0, firmwareVersionString=status['version'],
                  manufacturerName='MeshMesh', buildDate='', maxContacts=100, maxChannels=8,
                  frequency=0, bandwidth=0, spreadingFactor=0, codingRate=0, txPower=0,
                  maxTxPower=0, latitude=0, longitude=0, blePin=0, clientRepeat=False,
                  pathHashMode=0, manualAddContacts=False, autoAddConfig=0, autoAddMaxHops=0,
                  multiAcks=0, telemetryModeBase=0, telemetryModeLoc=0, telemetryModeEnv=0,
                  advertLocationPolicy=0, lastConnected=0, lastContactSync=0, isActive=False,
                  connectionMethods=[], knownRegions=[])
    return dict(version=1, exportDate=int(time.time()), appVersion='MeshMesh', appBuild=status['version'],
                devices=[device], contacts=[], channels=[], messages=[], messageRepeats=[],
                reactions=[], roomMessages=[], remoteNodeSessions=[], savedTracePaths=[],
                blockedChannelSenders=[], nodeStatusSnapshots=[], discoveredNodes=[])


def mirror_id(own, peer, stamp, body):
    # Shared with the optional MC1 extension. The radio reserves unique wire timestamps.
    raw = bytes.fromhex(own + peer) + stamp.to_bytes(4, 'little') + body.encode('utf-8')
    return str(uuid.UUID(bytes=hashlib.sha256(raw).digest()[:16]))


def add_conversation(data, entry, rows, own):
    peer = public_key(entry['peer'], entry['chat'])
    radio = data['devices'][0]['radioID']
    contact = identity(radio, peer)
    count = 0
    for m in rows:
        outgoing = m['outgoing']
        if m['protocol'] != 2 or (outgoing and (m['app'] or m['status'] not in (2, 3, 4))):
            continue
        sender, recipient = (own, entry['chat']) if outgoing else (entry['chat'], own)
        if m['source'] != sender or m['destination'] != recipient:
            continue  # Another local identity, e.g. after a key change.
        stamp = (m['sent_stamp'] if outgoing else m['session']) or m['time']
        date = m['time'] or stamp
        if not 0 < stamp <= 0xffffffff or not 0 < date <= 0xffffffff:
            continue
        data['messages'].append(dict(
            id=(mirror_id(own.zfill(16), entry['chat'].zfill(16), stamp, m['text']) if outgoing else
                identity(contact, sender, m['session'], m['id'], stamp, m['text'])),
            radioID=radio, contactID=contact, text=m['text'], timestamp=stamp,
            createdAt=date, sortDate=date, direction=int(outgoing),
            status=m['status'] if outgoing else 3, textType=0, pathLength=m.get('path_len', 255),
            isRead=True, heardRepeats=m.get('heard', 0), sendCount=m.get('tries', 1),
            retryAttempt=0, maxRetryAttempts=0, linkPreviewFetched=False,
            containsSelfMention=False, mentionSeen=True, failureSeen=True, timestampCorrected=False))
        if not outgoing:
            # MC1 matches later BLE copies by the six-byte sender prefix,
            # sender timestamp and body, even if the contact UUID was remapped.
            data['messages'][-1].update(
                senderKeyPrefix=base64.b64encode(bytes.fromhex(entry['peer'])[:6]).decode('ascii'),
                senderTimestamp=stamp)
        count += 1
    if count:
        data['contacts'].append(dict(
            id=contact, radioID=radio, publicKey=peer, name=entry['name'], typeRawValue=1,
            flags=0, outPathLength=255, outPath='', lastAdvertTimestamp=0, latitude=0,
            longitude=0, lastModified=0, isBlocked=False, isMuted=False, isFavorite=False,
            unreadCount=0, unreadMentionCount=0))
    return count


def write_backup(data, target):
    if not data['messages']:
        raise RuntimeError('No eligible M9 direct messages. Check firmware, archive and contacts.')
    data['manifest'] = {key[:-1] + 'Count': len(value) for key, value in data.items() if isinstance(value, list)}
    # Apple Compression .zlib expects raw DEFLATE without a zlib wrapper.
    codec = zlib.compressobj(wbits=-15)
    target.parent.mkdir(parents=True, exist_ok=True)
    total = 0
    with tempfile.NamedTemporaryFile(dir=target.parent, delete=False) as out:
        try:
            for chunk in json.JSONEncoder(ensure_ascii=False, separators=(',', ':')).iterencode(data):
                raw = chunk.encode('utf-8')
                total += len(raw)
                if total > 512 * 1024**2:
                    raise RuntimeError('Backup exceeds the MeshCore One import limit')
                out.write(codec.compress(raw))
            out.write(codec.flush())
            if out.tell() > 50 * 1024**2:
                raise RuntimeError('Compressed backup exceeds the MeshCore One import limit')
            out.flush()
            os.fsync(out.fileno())
            out.close()
            # A DM-only export must never replace a full phone backup.
            try:
                os.link(out.name, target)
            except FileExistsError:
                raise RuntimeError('Backup already exists. Choose a new filename.') from None
        finally:
            Path(out.name).unlink(missing_ok=True)


async def export(request, target):
    async def read(command):
        try:
            return json.loads(await request(command))
        except (json.JSONDecodeError, UnicodeError):
            raise RuntimeError('Invalid reply. Check M9 firmware, archive and connection.') from None

    status = await read('status')
    data = envelope(status)
    skipped = 0
    catalogue = await read('archive chats')
    seen = set()
    if not isinstance(catalogue, list):
        raise RuntimeError('Invalid archive catalogue')
    for entry in catalogue:
        if 'peer' not in entry:
            skipped += 1
            continue
        chat = entry['chat']
        public_key(entry['peer'], chat)
        count = entry['count']
        if chat in seen or type(count) is not int or count < 0:
            raise RuntimeError('Invalid archive entry')
        seen.add(chat)
        messages = []
        for first in range(0, count, 16):
            end = min(first + 16, count)
            page = await read(f'archive {chat} {end} {end-first}')
            if (page['chat'] != chat or page['first'] != first or page['total'] < count or
                    [m['index'] for m in page['messages']] != list(range(first, end))):
                raise RuntimeError('Archive changed or has missing records. Previous file preserved.')
            messages.extend(page['messages'])
        add_conversation(data, entry, messages, status['node'])
    write_backup(data, target)
    return len(data['messages']), skipped
