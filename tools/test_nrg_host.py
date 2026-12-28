# SPDX-License-Identifier: GPL-2.0-or-later
"""Run with python3 tools/test_nrg_host.py. No external disc images required."""
from pathlib import Path
from struct import pack
from subprocess import run
from tempfile import TemporaryDirectory

CHECK = r'''
#include "host_cd_image.h"
#include <cassert>
int main(int argc, char **argv)
{
    HostCdImage::Image cd;
    std::string error;
    assert(HostCdImage::IsImage(argv[1]));
    if (argc > 2) {
        assert(!cd.Open(argv[1], error) && !error.empty());
        return 0;
    }
    assert(cd.Open(argv[1], error));
    assert(!strcmp(cd.Label(), "TEST"));
    constexpr unsigned start = 18 + 150;
    assert(cd.Tracks() == 2 && cd.LeadOut() == start + 1);
    CdAudio::Track t;
    assert(cd.TrackAt(0, t) && !t.audio && !t.start && t.length == 18);
    assert(cd.TrackAt(1, t) && t.audio && t.number == 2 && t.start == start && t.length == 1);
    unsigned char audio[2352];
    assert(!cd.ReadAudio(start - 1, 1, audio));
    assert(cd.ReadAudio(start, 2, audio) == 1);
    for (unsigned i = 0; i < sizeof audio; ++i) assert(audio[i] == i % 256);
}
'''


def chunk(tag, data=b''):
    return tag + pack('>I', len(data)) + data


def image(dao, wide, invalid=False):
    width = 'Q' if wide else 'I'
    sector = 2352 if wide else 2048
    mode = 5 if wide else 0
    offset = sector if dao else 0
    data = bytearray(offset + 18 * sector)
    pos = offset + 16 * sector
    if wide:
        data[pos + 15] = 1
        pos += 16
    descriptor = memoryview(data)[pos:]
    descriptor[:7] = b'\x01CD001\x01'
    descriptor[40:44] = b'TEST'
    descriptor[129] = 8
    descriptor[156], descriptor[181], descriptor[188] = 34, 2, 1
    gap = len(data)
    audio = gap + (150 * 2352 if dao else 0)
    payload = bytes(data) + bytes(audio - gap) + bytes(i % 256 for i in range(2352))
    end = len(payload) + (2352 if invalid else 0)
    if dao:
        fmt = '>12xHB3x' + width * 3
        table = pack('>I16xBB', 22 + 2 * (42 if wide else 30), 1, 2)
        table += pack(fmt, sector, mode, 0, sector, gap)
        table += pack(fmt, 2352, 7, gap, audio, end)
        tag = b'DAOX' if wide else b'DAOI'
    else:
        fmt = '>QQII8x' if wide else '>IIII4x'
        table = pack(fmt, 0, gap, mode, 0)
        table += pack(fmt, audio, end - audio, 7, 18)
        tag = b'ETN2' if wide else b'ETNF'
    footer = (b'NER5' if wide else b'NERO') + pack('>' + width, len(payload))
    return payload + chunk(b'SINF', pack('>I', 2)) + chunk(tag, table) + chunk(b'END!') + footer


if __name__ == '__main__':
    with TemporaryDirectory() as tmp:
        check = Path(tmp) / 'check'
        path = Path(tmp) / 'mixed.NrG'
        run(['c++', '-std=c++17', '-I', Path(__file__).resolve().parent, '-x', 'c++', '-', '-o', check],
            input=CHECK, text=True, check=True)
        for dao in (False, True):
            for wide in (False, True):
                valid = image(dao, wide)
                path.write_bytes(valid)
                run([check, path], check=True)
                for bad in (valid[:-1], image(dao, wide, True), valid.replace(b'END!', b'XXXX')):
                    path.write_bytes(bad)
                    run([check, path, 'invalid'], check=True)
    print('HOST NRG PASS')
