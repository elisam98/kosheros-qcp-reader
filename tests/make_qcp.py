# make_qcp.py sample.qcp out.qcp seed: the sample's header with random frames of every rate.
import random, struct, sys
d = open(sys.argv[1], 'rb').read(); r = random.Random(int(sys.argv[3]))
i = d.index(b'data'); head = bytearray(d[:i])
struct.pack_into('<H', head, 20 + 102, 0)   # packet size 0: the size depends on the rate
struct.pack_into('<I', head, 20 + 110, 5)
for k, (size, rate) in enumerate([(34, 4), (16, 3), (7, 2), (3, 1), (0, 0)]):
    head[20 + 114 + 2 * k:20 + 116 + 2 * k] = bytes([size, rate])
sizes = {0: 0, 1: 3, 2: 7, 3: 16, 4: 34}; body = bytearray()
for _ in range(400):
    rate = r.choice([1, 2, 3, 3, 4, 4, 4]); p = bytearray(r.randbytes(sizes[rate]))
    if rate == 4 and r.random() < .9: p[-1] &= 0xfc
    body += bytes([rate]) + p
open(sys.argv[2], 'wb').write(bytes(head) + b'data' + struct.pack('<I', len(body)) + bytes(body))
