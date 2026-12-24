#!/usr/bin/env python3
"""trace-compare.py <a.trace> <b.trace> [tolerance]

Compares two records made by Lab/trace.sh, call by call. Whole numbers and
bytes must be equal; floats may differ by the tolerance (default 1e-4,
absolute, or relative for large values). Prints the first calls that differ,
with where in the call, and a summary. Exit status 1 if anything differs."""
import struct, sys
from array import array

UNI, HIDDEN, PART = 384, 4096, 24
UNIFORMS = [(0, 'view-projection'), (16, 'shadow view-projection'), (32, 'inverse view-projection'), (48, 'eye'), (51, 'time'),
            (52, 'sun'), (55, 'day'), (56, 'high'), (57, 'lamps'), (58, 'room'), (59, 'light count'), (60, 'width'), (61, 'height'),
            (62, 'roughness'), (63, 'silver'), (64, 'lights'), (320, 'contacts'), (380, 'focus'), (383, 'yaw')]
FIELDS = ['m%d' % i for i in range(16)] + ['red', 'green', 'blue', 'emission', 'wind', 'fx', 'group', 'mesh']

def records(path):
    data = open(path, 'rb').read(); at = 0
    while at < len(data):
        tag = data[at:at + 4].decode(); size, = struct.unpack_from('<I', data, at + 4)
        yield tag, data[at + 8:at + 8 + size]; at += 8 + size

def uniform(i):
    name = [n for start, n in UNIFORMS if start <= i][-1]; start = [s for s, n in UNIFORMS if s <= i][-1]
    return '%s[%d]' % (name, i - start)

def sections(tag, b):
    """(name, kind, bytes, describe) for each part of a record's payload."""
    if tag == 'STRT':
        w, h, floats, idx, meshes, fixed, stages = struct.unpack_from('<iiIIIII', b, 0); at = 28
        vox = len(b) - at - (floats + idx + meshes * 5 + fixed * PART + UNI) * 4
        yield 'header', 'bytes', b[:at], None
        for name, kind, size, what in (('vertices', 'f', floats * 4, lambda i: 'vertex %d %s' % (i // 6, 'xyzabc'[i % 6])),
                                       ('indices', 'bytes', idx * 4, None), ('descriptors', 'bytes', meshes * 20, None),
                                       ('town parts', 'f', fixed * PART * 4, lambda i: 'part %d %s' % (i // PART, FIELDS[i % PART])),
                                       ('voxels', 'bytes', vox, None), ('uniforms', 'f', UNI * 4, uniform)):
            yield name, kind, b[at:at + size], what; at += size
    elif tag == 'BEGN':
        yield 'refresh', 'bytes', b[:4], None
        yield 'uniforms', 'f', b[4:4 + UNI * 4], uniform
        yield 'hidden groups', 'bytes', b[4 + UNI * 4:], None
    elif tag == 'PAIN':
        yield 'part count and refresh', 'bytes', b[:8], None
        yield 'uniforms', 'f', b[8:8 + UNI * 4], uniform
        yield 'hidden groups', 'bytes', b[8 + UNI * 4:8 + UNI * 4 + HIDDEN], None
        yield 'parts', 'f', b[8 + UNI * 4 + HIDDEN:], lambda i: 'part %d %s' % (i // PART, FIELDS[i % PART])
    elif tag == 'UIQD':
        yield 'quads', 'h', b[4:4 + 20 * struct.unpack_from('<I', b, 0)[0]], lambda i: 'quad %d %s' % (i // 10, ['x', 'y', 'w', 'h', 'u', 'v', 'uw', 'vh', 'rg', 'ba'][i % 10])
    elif tag == 'TONE':
        yield 'tone', 'f', b[:16], lambda i: ['frequency', 'length', 'volume', 'delay'][i]
        yield 'wave', 'bytes', b[16:], None
    elif tag == 'CLIP':
        yield 'clip', 'bytes', b[:12], None
        yield 'gain', 'f', b[12:], lambda i: 'gain'
    else:
        yield 'bytes', 'bytes', b, None

def main():
    a, b = sys.argv[1], sys.argv[2]; tol = float(sys.argv[3]) if len(sys.argv) > 3 else 1e-4
    A, B = list(records(a)), list(records(b))
    frame = -1; shown = 0; bad = 0; worst = 0.0; inexact = 0; floats = 0
    for n, ((ta, pa), (tb, pb)) in enumerate(zip(A, B)):
        if ta == 'BEGN': frame += 1
        where = 'call %d %s (frame %d)' % (n, ta, frame)
        if ta != tb:
            print('%s: the other record has %s here' % (where, tb)); bad += 1; break
        for (name, kind, xa, what), (_, _, xb, _) in zip(sections(ta, pa), sections(tb, pb)):
            problem = None
            if len(xa) != len(xb): problem = '%s: %d bytes against %d' % (name, len(xa), len(xb))
            elif kind == 'bytes':
                if xa != xb:
                    i = next(i for i in range(len(xa)) if xa[i] != xb[i]); problem = '%s differ from byte %d: %d against %d' % (name, i, xa[i], xb[i])
            elif xa != xb:
                va, vb = array(kind, xa), array(kind, xb); count = 0; first = None
                for i, (p, q) in enumerate(zip(va, vb)):
                    if p == q: continue
                    d = abs(p - q)
                    if kind == 'f':
                        inexact += 1; worst = max(worst, d)
                        if d <= tol * max(1.0, abs(p), abs(q)): continue
                    count += 1
                    if first is None: first = (i, p, q)
                if kind == 'f': floats += len(va)
                if count:
                    i, p, q = first; problem = '%s: %d values differ, first %s: %r against %r' % (name, count, what(i), p, q)
            if problem:
                bad += 1
                if shown < 12: print('%s: %s' % (where, problem)); shown += 1
    if len(A) != len(B): print('%d calls against %d' % (len(A), len(B))); bad += 1
    print('%d calls, %d frames; %d differences%s; floats not bit-equal: %d, largest gap %.3g'
          % (min(len(A), len(B)), frame + 1, bad, '' if bad <= shown else ' (first %d shown)' % shown, inexact, worst))
    sys.exit(1 if bad else 0)

main()
