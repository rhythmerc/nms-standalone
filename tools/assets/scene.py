"""What the engine handed to its draw functions in a frame that runtime/scene.c wrote down (NMS_SCENE).
  python scene.py <scene.bin> [--materials]"""
import collections, struct, sys

class Scene:
    def __init__(self, path):
        d = memoryview(open(path, 'rb').read()); p = 0
        self.calls, self.memory, self.buffer, self.image, self.pixels, self.geometry, self.state, self.passes, self.space, self.clock = [], {}, {}, {}, {}, {}, {}, {}, {}, {}
        while p + 24 <= len(d):
            tag = bytes(d[p:p + 8]).rstrip(b'\0').decode(); at, n = struct.unpack('<QQ', d[p + 8:p + 24]); b = d[p + 24:p + 24 + n]; p += 24 + n
            if tag == 'call':
                order, more, stereo, count, f, call = struct.unpack('<4I2Q', b[32:64])
                self.calls.append({'context': bytes(b[:32]).split(b'\0')[0].decode(), 'order': order, 'function': f, 'call': call, 'count': count, 'entries': []})
            elif tag == 'after': bound = next(c for c in reversed(self.calls) if c['call'] == at)['bound'] = {}
            elif tag == 'bound': bound[at] = b
            elif tag == 'layout': self.layout = b
            elif tag == 'pass': self.passes[bytes(b).split(b'\0')[0].decode()] = at
            elif tag == 'state': self.calls[-1]['state'] = b
            elif tag == 'extra': extra = struct.unpack('<Q', b)[0]
            elif tag == 'entry': self.calls[-1]['entries'].append({'at': at, 'bytes': b, 'extra': extra})
            elif tag == 'buffers': self.calls[-1]['entries'][-1]['buffers'] = struct.unpack('<3Q3I', b[:36])
            elif tag == 'many': self.calls[-1]['entries'][-1]['many'] = struct.unpack('<3Q2I3fI', b[:48])
            else: getattr(self, tag)[at] = b

if __name__ == '__main__':
    s = Scene(sys.argv[1])
    print('%d lists, %d buffers, %d images, %d meshes, %d pieces of memory' % (len(s.calls), len(s.buffer), len(s.image), len(s.geometry), len(s.memory)))
    for c in s.calls: print('%-34s %x order %d: %5d, of them with a mesh %d' % (c['context'], c['function'], c['order'], c['count'], sum(e.get('buffers', [0])[0] != 0 for e in c['entries'])))
