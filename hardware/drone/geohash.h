#pragma once
// geohash.h：Geohash 編碼
// ── Geohash 編碼 (base32) ───────────────────────────────────────
static void geohashEncode(double lat, double lng, int precision, char *out) {
    static const char kBase32[] = "0123456789bcdefghjkmnpqrstuvwxyz";
    double latLo = -90, latHi = 90, lngLo = -180, lngHi = 180;
    bool evenBit = true;
    int bit = 0, ch = 0, n = 0;
    while (n < precision) {
        if (evenBit) {
            double mid = (lngLo + lngHi) / 2;
            if (lng >= mid) { ch = (ch << 1) | 1; lngLo = mid; } else { ch <<= 1; lngHi = mid; }
        } else {
            double mid = (latLo + latHi) / 2;
            if (lat >= mid) { ch = (ch << 1) | 1; latLo = mid; } else { ch <<= 1; latHi = mid; }
        }
        evenBit = !evenBit;
        if (++bit == 5) { out[n++] = kBase32[ch]; bit = 0; ch = 0; }
    }
    out[n] = 0;
}

