# Ultra Packed SA v1 (experimental)

This is a lossless PC container for a complete editable SOAR file, not a new Amiga playback format. The existing SOAR, raw Packed SA and historical LH formats remain unchanged. The entire SOAR byte stream (including metadata) is preserved. The standard parser and its normal capacity policy are applied after expansion. A source archive in SA Studio follows the existing expanded-SOAR restoration policy.

## Wire format

| Offset | Bytes | Contents |
|---|---:|---|
| 0 | 8 | ASCII `SAULV1.0` |
| 8 | 4 | Uncompressed SOAR size, unsigned big-endian |
| 12 | 4 | Adler-32 of uncompressed SOAR, unsigned big-endian |
| 16 | remaining | Standard raw LZMA1, lc=3, lp=0, pb=2, dictionary=65536 bytes, explicit EOS marker |

Limits: 32 MiB for the complete container and for expanded bytes; valid expanded length and SOARV1.0 signature required. The decoder rejects truncation, invalid distances, output overflow, premature EOS, trailing bytes, bad range termination and checksum mismatches. Adler-32 is an accidental corruption check, not an authentication mechanism.

The pure Lua 5.1-compatible encoder uses a bounded hash chain, greedy parsing and recent-distance reuse. It is not a port of the optimized SDK encoder. The C++20 decoder is independent and requires no linked compression library. Both implement the published LZMA format; see the [LZMA specification](https://github.com/jljusten/LZMA-SDK/blob/master/DOC/lzma-specification.txt). Compression effectiveness depends on the input. In particular already compressed/high entropy samples can increase in size. No claim of optimal compression is made.

Independent Python/liblzma reference (raw payload only):

```python
import lzma, struct, zlib
from pathlib import Path
raw = Path('input.sa').read_bytes()
assert raw.startswith(b'SOARV1.0')
filters = [dict(id=lzma.FILTER_LZMA1, dict_size=65536, lc=3, lp=0, pb=2)]
payload = lzma.compress(raw, format=lzma.FORMAT_RAW, filters=filters)
Path('input_ultra.sa').write_bytes(b'SAULV1.0' + struct.pack('>II', len(raw), zlib.adler32(raw)) + payload)
```

Python is only a development/reference test, not a player or Renoise dependency.
