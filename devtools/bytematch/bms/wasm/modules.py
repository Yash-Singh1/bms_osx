"""Static Source factories for WASI. Keep each module's definitions private."""

from io import BytesIO
from pathlib import Path
import subprocess
import sys


def number(source):
    result = 0
    for bit in range(0, 35, 7):
        n = source.read(1)[0]
        result |= (n & 127) << bit
        if n < 128:
            return result
    raise ValueError("Invalid object integer")


def encode(value):
    return bytes([value]) if value < 128 else bytes([128 | value & 127]) + encode(value >> 7)


def block(data):
    return encode(len(data)) + data


def read(source):
    return source.read(number(source))


def symbols(data, module):
    # WASM linking v2. Relocations refer to symbol indices. Leave imports shared.
    stream = BytesIO(data)
    count  = number(stream)
    result = bytearray(encode(count))
    found  = False
    for _ in range(count):
        kind  = number(stream)
        flags = number(stream)
        start = b"" if kind == 1 else encode(number(stream))
        named = kind == 1 or (kind != 3 and (not flags & 16 or flags & 64))
        name  = read(stream) if named else b""
        end   = b""
        if kind == 1 and not flags & 16:
            end = b"".join(encode(number(stream)) for _ in range(3))
        if not flags & (2 | 16) and kind != 3:
            if kind == 0 and name == b"CreateInterface":
                name  = b"bms_factory_" + module
                found = True
            elif module != b"launcher" or name != b"LauncherMain":
                flags = (flags & ~(1 | 32)) | 2
        result += encode(kind) + encode(flags) + start + (block(name) if named else b"") + end
    if stream.read() or not found:
        raise ValueError(f"{module}: bad symbol table or missing factory")
    return result


def groups(data, module):
    # identical weak definitions from separate modules may refer to different globals.
    stream = BytesIO(data)
    count  = number(stream)
    result = bytearray(encode(count))
    for _ in range(count):
        result += block(module + b"." + read(stream))
        result += encode(number(stream))
        length  = number(stream)
        result += encode(length)
        for _ in range(length):
            result += encode(number(stream)) + encode(number(stream))
    if stream.read():
        raise ValueError("Bad COMDAT section")
    return result


def localize(path, module):
    stream = BytesIO(path.read_bytes())
    output = bytearray(stream.read(8))
    while section := stream.read(1):
        data = read(stream)
        if section == b"\0":
            info = BytesIO(data)
            if read(info) == b"linking":
                if number(info) != 2:
                    raise ValueError("Expected WebAssembly linking version 2")
                data = bytearray(block(b"linking") + encode(2))
                while which := info.read(1):
                    payload = read(info)
                    if which == b"\x08":
                        payload = symbols(payload, module)
                    elif which == b"\x07":
                        payload = groups(payload, module)
                    data += which + block(payload)
        output += section + block(data)
    path.write_bytes(output)


if __name__ == "__main__":
    linker, output, module, archive, *deps = sys.argv[1:]
    subprocess.run([linker, "-r", "--whole-archive", archive, "--no-whole-archive", *deps, "-o", output], check=True)
    localize(Path(output), module.encode("ascii"))
