"""Three loopback-only SNMPv2c fixtures. Implement only the GETs used in the lab."""
import argparse
import selectors
import socket
import time

COMMUNITY = b"netwatch-lab"
# BER contents for 1.3.6.1.2.1 followed by single-byte subidentifiers.
ROOT = bytes.fromhex("2b 06 01 02 01")
IF = ROOT + bytes([2, 2, 1])
IFX = ROOT + bytes([31, 1, 1, 1])


def tlv(tag, value):
    n = len(value)
    length = bytes([n]) if n < 128 else b"\x82" + n.to_bytes(2, "big")
    return bytes([tag]) + length + value


def number(tag, n):
    return tlv(tag, n.to_bytes(n.bit_length() // 8 + 1, "big"))


class Reader:
    def __init__(self, data):
        self.data = data

    def take(self, expected):
        tag, size = self.data[:2]
        if tag != expected:
            raise ValueError("unexpected tag")
        offset = 2
        if size >= 128:
            width = size - 128
            if width not in (1, 2):
                raise ValueError("bad length")
            offset += width
            size = int.from_bytes(self.data[2:offset], "big")
        if offset + size > len(self.data):
            raise ValueError("truncated value")
        result = self.data[offset:offset + size]
        self.data = self.data[offset + size:]
        return result


def respond(packet, values):
    message = Reader(Reader(packet).take(0x30))
    if message.take(2) != b"\x01" or message.take(4) != COMMUNITY:
        raise ValueError("unexpected version or community")
    request = Reader(message.take(0xa0))
    request_id = request.take(2)
    request.take(2)
    request.take(2)
    bindings = Reader(request.take(0x30))
    body = bytearray()
    while bindings.data:
        item = Reader(bindings.take(0x30))
        oid = item.take(6)
        item.take(5)
        value = values.get(oid, tlv(0x80, b""))
        body.extend(tlv(0x30, tlv(6, oid) + value))
    response = tlv(2, request_id) + number(2, 0) * 2 + tlv(0x30, body)
    return tlv(0x30, number(2, 1) + tlv(4, COMMUNITY) + tlv(0xa2, response))


def counters(node, poll, elapsed):
    # Poll numbers make the demo reproducible even on a slow laptop.
    down = node == 1 and 3 <= poll <= 5
    errors = 8 if node == 0 and poll >= 4 else 0
    return {
        ROOT + bytes([1, 3, 0]): number(0x43, int(elapsed * 100) % 2**32),
        IF + bytes([8, 1]): number(2, 2 if down else 1),
        IFX + bytes([6, 1]): number(0x46, 2**34 + int(elapsed * (node + 1) * 1250000)),
        IFX + bytes([10, 1]): number(0x46, int(elapsed * (node + 1) * 625000)),
        IF + bytes([14, 1]): number(0x41, errors),
        IFX + bytes([19, 1]): number(0x43, 0),
    }


def run(ports):
    selector = selectors.DefaultSelector()
    for i, port in enumerate(ports):
        sock = socket.socket(socket.AF_INET, socket.SOCK_DGRAM)
        sock.bind(("127.0.0.1", port))
        selector.register(sock, selectors.EVENT_READ, i)
    counts = [0] * 3
    start = time.monotonic()
    print("READY", *(key.fileobj.getsockname()[1] for key in selector.get_map().values()),
          flush=True)
    while True:
        for key, _ in selector.select():
            packet, sender = key.fileobj.recvfrom(4096)
            idx = key.data
            seq = counts[idx] + 1
            try:
                reply = respond(packet, counters(idx, seq, time.monotonic() - start))
            except ValueError:
                continue
            counts[idx] = seq
            if idx == 2 and 3 <= seq <= 5:
                continue
            key.fileobj.sendto(reply, sender)


if __name__ == "__main__":
    parser = argparse.ArgumentParser()
    parser.add_argument("--auto", action="store_true", help="allocate free UDP ports")
    try:
        run([0] * 3 if parser.parse_args().auto else [11611, 11612, 11613])
    except KeyboardInterrupt:
        pass
