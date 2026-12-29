"""Validate PE imports in a Shield EXE/ZIP without executing its contents."""
import json
from pathlib import Path
import re
import struct
import sys
import zipfile

MARKER = b'OLIVIA_SHIELD_OVERLAY_V1\0'


def validate_pe(data, label):
    issues, imports = [], []
    try:
        if data[:2] != b'MZ':
            raise ValueError('missing DOS header')
        pe = struct.unpack_from('<I', data, 60)[0]
        if data[pe:pe + 4] != b'PE\0\0':
            raise ValueError('missing PE signature')
        count, optional_size = struct.unpack_from('<H', data, pe + 6)[0], struct.unpack_from('<H', data, pe + 20)[0]
        optional = pe + 24
        magic = struct.unpack_from('<H', data, optional)[0]
        if magic not in (0x10b, 0x20b):
            raise ValueError('unknown optional header')
        directories = optional + (112 if magic == 0x20b else 96)
        sections = []
        for index in range(count):
            pos = optional + optional_size + index * 40
            virtual_size, virtual_address, raw_size, raw = struct.unpack_from('<IIII', data, pos + 8)
            sections.append((virtual_address, virtual_size, raw_size, raw))

        def at(rva, length=1):
            for virtual_address, virtual_size, raw_size, raw in sections:
                offset = rva - virtual_address
                if 0 <= offset < max(virtual_size, raw_size):
                    if offset + length > raw_size or raw + offset + length > len(data):
                        raise ValueError('RVA outside backed section: ' + hex(rva))
                    return raw + offset
            raise ValueError('unmapped RVA: ' + hex(rva))

        def string_at(rva):
            value = bytearray()
            for index in range(4096):
                byte = data[at(rva + index)]
                if not byte:
                    return bytes(value)
                value.append(byte)
            raise ValueError('unterminated import name')

        directory, size = struct.unpack_from('<II', data, directories + 8)
        if directory:
            terminated = False
            for index in range(min(size // 20, 4096)):
                descriptor = struct.unpack_from('<IIIII', data, at(directory + index * 20, 20))
                if not any(descriptor):
                    terminated = True
                    break
                name = string_at(descriptor[3])
                decoded = name.decode('ascii', 'backslashreplace')
                imports.append(decoded)
                if not re.fullmatch(rb'[A-Za-z0-9_.-]+\.dll', name, re.I):
                    issues.append('Invalid DLL name at RVA ' + hex(descriptor[3]) + ': ' + repr(name[:100]))
                thunk = descriptor[0] or descriptor[4]
                width = 8 if magic == 0x20b else 4
                for thunk_index in range(65536):
                    try:
                        value = int.from_bytes(data[at(thunk + width * thunk_index, width):][:width], 'little')
                    except ValueError as error:
                        issues.append('Invalid thunk in ' + decoded + ': ' + str(error))
                        break
                    if not value:
                        break
                    if value & (1 << (width * 8 - 1)):
                        continue
                    try:
                        function = string_at(value + 2)
                    except ValueError as error:
                        issues.append('Invalid symbol RVA in ' + decoded + ': ' + str(error))
                        break
                    if not function or any(byte < 33 or byte > 126 for byte in function):
                        issues.append('Invalid imported symbol in ' + decoded)
                        break
                else:
                    issues.append('Unterminated import thunk table in ' + decoded)
            if not terminated:
                issues.append('Unterminated import descriptor table')
    except (ValueError, struct.error, IndexError) as error:
        issues.append(str(error))
    return {'file': label, 'bytes': len(data), 'imports': imports, 'issues': issues}


def validate_blob(data, label):
    results = [validate_pe(data, label)]
    if data.endswith(MARKER):
        end = len(data) - len(MARKER) - 8
        length = struct.unpack_from('<Q', data, end)[0]
        pos = end - length
        if pos < 0:
            raise ValueError('Invalid overlay length')
        count = struct.unpack_from('<I', data, pos)[0]
        pos += 4
        for _ in range(count):
            name_length = struct.unpack_from('<H', data, pos)[0]
            pos += 2
            name = data[pos:pos + name_length].decode('utf-8')
            pos += name_length
            length = struct.unpack_from('<Q', data, pos)[0]
            pos += 8
            if pos + length > end:
                raise ValueError('Overlay entry outside payload')
            if name.lower().endswith(('.exe', '.dll')):
                results.extend(validate_blob(data[pos:pos + length], label + ' :: ' + name))
            pos += length
        if pos != end:
            raise ValueError('Overlay size mismatch')
    return results


def validate(path):
    if zipfile.is_zipfile(path):
        results = []
        with zipfile.ZipFile(path) as archive:
            for name in archive.namelist():
                if name.lower().endswith(('.exe', '.dll')):
                    results.extend(validate_blob(archive.read(name), name))
        if not results:
            raise ValueError('No PE files in ZIP')
        return results
    return validate_blob(path.read_bytes(), path.name)


if __name__ == '__main__':
    results = validate(Path(sys.argv[1]))
    report = {'ok': all(not item['issues'] for item in results), 'files': results,
              'scope': 'Static import validation only; does not verify signatures, authentication or runtime behavior.'}
    print(json.dumps(report, indent=2, ensure_ascii=True))
    sys.exit(0 if report['ok'] else 1)
