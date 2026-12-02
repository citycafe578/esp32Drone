"""連線認證：g++ 編譯 hardware/common/link_auth.h，和這裡的 Python 參考實作 (SipHash-2-4) 互相比對。"""
import pathlib
import random
import shutil
import struct
import subprocess

import pytest

COMMON = pathlib.Path(__file__).resolve().parents[3] / 'hardware' / 'common'

pytestmark = pytest.mark.skipif(shutil.which('g++') is None, reason='g++ not installed')

M64 = (1 << 64) - 1


def _rotl(x, b):
    return ((x << b) | (x >> (64 - b))) & M64


def siphash24(key: bytes, data: bytes) -> int:
    k0, k1 = struct.unpack('<QQ', key)
    v0, v1 = 0x736F6D6570736575 ^ k0, 0x646F72616E646F6D ^ k1
    v2, v3 = 0x6C7967656E657261 ^ k0, 0x7465646279746573 ^ k1

    def rnd(v0, v1, v2, v3):
        v0 = (v0 + v1) & M64; v1 = _rotl(v1, 13); v1 ^= v0; v0 = _rotl(v0, 32)
        v2 = (v2 + v3) & M64; v3 = _rotl(v3, 16); v3 ^= v2
        v0 = (v0 + v3) & M64; v3 = _rotl(v3, 21); v3 ^= v0
        v2 = (v2 + v1) & M64; v1 = _rotl(v1, 17); v1 ^= v2; v2 = _rotl(v2, 32)
        return v0, v1, v2, v3

    n = len(data)
    for i in range(0, n - n % 8, 8):
        m = struct.unpack('<Q', data[i:i + 8])[0]
        v3 ^= m
        v0, v1, v2, v3 = rnd(v0, v1, v2, v3)
        v0, v1, v2, v3 = rnd(v0, v1, v2, v3)
        v0 ^= m
    b = (n << 56) & M64
    for i, c in enumerate(data[n - n % 8:]):
        b |= c << (8 * i)
    v3 ^= b
    v0, v1, v2, v3 = rnd(v0, v1, v2, v3)
    v0, v1, v2, v3 = rnd(v0, v1, v2, v3)
    v0 ^= b
    v2 ^= 0xFF
    for _ in range(4):
        v0, v1, v2, v3 = rnd(v0, v1, v2, v3)
    return v0 ^ v1 ^ v2 ^ v3


def test_python_reference_matches_official_vector():
    key = bytes(range(16))
    assert siphash24(key, bytes(range(15))) == 0xA129CA6149BE45E5


CPP = r"""
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <vector>
#include "link_auth.h"
// stdin 一行一個指令：
//   seal <counter> <hex body>        -> 印出封包 hex
//   open <hex packet>                -> 印出 "ok <counter> <hex body>" 或 "bad"
//   guard <ms> <counter> <ka 0/1>    -> 依序餵給 ReplayGuard，印出 accept / reject
static std::vector<uint8_t> unhex(const char *s) {
    std::vector<uint8_t> v;
    for (size_t i = 0; s[i] && s[i + 1]; i += 2) { char b[3] = {s[i], s[i + 1], 0}; v.push_back((uint8_t) strtol(b, nullptr, 16)); }
    return v;
}
int main() {
    char cmd[16], a[4096]; unsigned long x, y; int z;
    linkauth::ReplayGuard g;
    while (scanf("%15s", cmd) == 1) {
        if (!strcmp(cmd, "seal")) {
            scanf("%lu %4095s", &x, a);
            auto b = unhex(a); b.resize(b.size() + linkauth::kTrailer);
            size_t n = linkauth::seal(b.data(), b.size() - linkauth::kTrailer, (uint32_t) x);
            for (size_t i = 0; i < n; i++) printf("%02x", b[i]);
            printf("\n");
        } else if (!strcmp(cmd, "open")) {
            scanf("%4095s", a);
            auto b = unhex(a); size_t bl; uint32_t c;
            if (linkauth::open(b.data(), b.size(), &bl, &c)) {
                printf("ok %u ", (unsigned) c);
                for (size_t i = 0; i < bl; i++) printf("%02x", b[i]);
                printf("\n");
            } else printf("bad\n");
        } else if (!strcmp(cmd, "guard")) {
            scanf("%lu %lu %d", &x, &y, &z);
            bool ok = g.silent((uint32_t) x) ? (z != 0) : g.fresh((uint32_t) y);
            if (ok) g.accept((uint32_t) y, (uint32_t) x);
            printf(ok ? "accept\n" : "reject\n");
        }
    }
}
"""


@pytest.fixture(scope='module')
def tool(tmp_path_factory):
    d = tmp_path_factory.mktemp('auth')
    (d / 'm.cpp').write_text(CPP)
    exe = d / 'm'
    r = subprocess.run(['g++', '-std=c++11', f'-I{COMMON}', str(d / 'm.cpp'), '-o', str(exe)], capture_output=True, text=True)
    assert r.returncode == 0, r.stderr
    return exe


def run(exe, lines):
    r = subprocess.run([str(exe)], input='\n'.join(lines) + '\n', capture_output=True, text=True)
    return r.stdout.split('\n')[:-1]


def key():
    import re
    txt = (COMMON / 'link_key.h').read_text()
    return bytes(int(h, 16) for h in re.findall(r'0x([0-9A-Fa-f]{2})', txt))


def test_key_is_16_bytes_and_not_all_zero():
    k = key()
    assert len(k) == 16 and any(k)


def test_cpp_seal_matches_python_reference(tool):
    rng = random.Random(1)
    cases = []
    for n in (1, 7, 8, 11, 29, 40):
        body = bytes(rng.randrange(256) for _ in range(n))
        cases.append((rng.randrange(1 << 32), body))
    out = run(tool, [f'seal {c} {b.hex()}' for c, b in cases])
    for (c, body), got in zip(cases, out):
        msg = body + struct.pack('<I', c)
        want = body + struct.pack('<I', c) + struct.pack('<Q', siphash24(key(), msg))
        assert bytes.fromhex(got) == want


def test_open_accepts_good_and_rejects_tampered(tool):
    body = bytes.fromhex('0000050dc0f9c0f9c0f90000')[:11]
    pkt = body + struct.pack('<I', 77)
    pkt += struct.pack('<Q', siphash24(key(), pkt))
    bad_body = bytes([pkt[0] ^ 1]) + pkt[1:]
    bad_ctr = pkt[:len(body)] + struct.pack('<I', 78) + pkt[len(body) + 4:]
    bad_tag = pkt[:-1] + bytes([pkt[-1] ^ 0x80])
    out = run(tool, [f'open {pkt.hex()}', f'open {bad_body.hex()}', f'open {bad_ctr.hex()}', f'open {bad_tag.hex()}',
                     f'open {body.hex()}', 'open 00'])
    assert out[0] == f'ok 77 {body.hex()}'
    assert out[1:] == ['bad'] * 5


def test_replay_guard_rules(tool):
    out = run(tool, [
        'guard 0 100 0',      # 剛開機：不是保活封包 -> 拒絕
        'guard 0 100 1',      # 保活封包 -> 建立基準
        'guard 50 101 0',     # 遞增 -> 接受
        'guard 60 101 0',     # 重放 -> 拒絕
        'guard 70 99 0',      # 舊的 -> 拒絕
        'guard 80 105 0',     # 跳號 (掉包) 仍接受
        'guard 2000 50 0',    # 靜默超過 1 秒：一般封包不能重新同步
        'guard 2000 50 1',    # 保活封包可以，基準重設
        'guard 2050 51 0',
        'guard 2060 4294967295 0',  # 迴繞：51 -> 0xFFFFFFFF 差 -52 (舊的)，拒絕
    ])
    assert out == ['reject', 'accept', 'accept', 'reject', 'reject', 'accept', 'reject', 'accept', 'accept', 'reject']
