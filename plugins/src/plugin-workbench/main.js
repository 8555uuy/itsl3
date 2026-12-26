// 插件开发工作台（plugin-workbench）
// 原生纯 JS 插件：导出 apply(ctx)，通过 ctx.ui 声明式组件树实现。
// ==== Pure JS SHA-256 / SHA-512 / Ed25519 (RFC 8032) ====
var K256 = [0x428a2f98, 0x71374491, 0xb5c0fbcf, 0xe9b5dba5, 0x3956c25b, 0x59f111f1, 0x923f82a4, 0xab1c5ed5, 0xd807aa98, 0x12835b01, 0x243185be, 0x550c7dc3, 0x72be5d74, 0x80deb1fe, 0x9bdc06a7, 0xc19bf174, 0xe49b69c1, 0xefbe4786, 0x0fc19dc6, 0x240ca1cc, 0x2de92c6f, 0x4a7484aa, 0x5cb0a9dc, 0x76f988da, 0x983e5152, 0xa831c66d, 0xb00327c8, 0xbf597fc7, 0xc6e00bf3, 0xd5a79147, 0x06ca6351, 0x14292967, 0x27b70a85, 0x2e1b2138, 0x4d2c6dfc, 0x53380d13, 0x650a7354, 0x766a0abb, 0x81c2c92e, 0x92722c85, 0xa2bfe8a1, 0xa81a664b, 0xc24b8b70, 0xc76c51a3, 0xd192e819, 0xd6990624, 0xf40e3585, 0x106aa070, 0x19a4c116, 0x1e376c08, 0x2748774c, 0x34b0bcb5, 0x391c0cb3, 0x4ed8aa4a, 0x5b9cca4f, 0x682e6ff3, 0x748f82ee, 0x78a5636f, 0x84c87814, 0x8cc70208, 0x90befffa, 0xa4506ceb, 0xbef9a3f7, 0xc67178f2];
var IV256 = [0x6a09e667, 0xbb67ae85, 0x3c6ef372, 0xa54ff53a, 0x510e527f, 0x9b05688c, 0x1f83d9ab, 0x5be0cd19];
var K512 = [[0x428a2f98,0xd728ae22], [0x71374491,0x23ef65cd], [0xb5c0fbcf,0xec4d3b2f], [0xe9b5dba5,0x8189dbbc], [0x3956c25b,0xf348b538], [0x59f111f1,0xb605d019], [0x923f82a4,0xaf194f9b], [0xab1c5ed5,0xda6d8118], [0xd807aa98,0xa3030242], [0x12835b01,0x45706fbe], [0x243185be,0x4ee4b28c], [0x550c7dc3,0xd5ffb4e2], [0x72be5d74,0xf27b896f], [0x80deb1fe,0x3b1696b1], [0x9bdc06a7,0x25c71235], [0xc19bf174,0xcf692694], [0xe49b69c1,0x9ef14ad2], [0xefbe4786,0x384f25e3], [0x0fc19dc6,0x8b8cd5b5], [0x240ca1cc,0x77ac9c65], [0x2de92c6f,0x592b0275], [0x4a7484aa,0x6ea6e483], [0x5cb0a9dc,0xbd41fbd4], [0x76f988da,0x831153b5], [0x983e5152,0xee66dfab], [0xa831c66d,0x2db43210], [0xb00327c8,0x98fb213f], [0xbf597fc7,0xbeef0ee4], [0xc6e00bf3,0x3da88fc2], [0xd5a79147,0x930aa725], [0x06ca6351,0xe003826f], [0x14292967,0x0a0e6e70], [0x27b70a85,0x46d22ffc], [0x2e1b2138,0x5c26c926], [0x4d2c6dfc,0x5ac42aed], [0x53380d13,0x9d95b3df], [0x650a7354,0x8baf63de], [0x766a0abb,0x3c77b2a8], [0x81c2c92e,0x47edaee6], [0x92722c85,0x1482353b], [0xa2bfe8a1,0x4cf10364], [0xa81a664b,0xbc423001], [0xc24b8b70,0xd0f89791], [0xc76c51a3,0x0654be30], [0xd192e819,0xd6ef5218], [0xd6990624,0x5565a910], [0xf40e3585,0x5771202a], [0x106aa070,0x32bbd1b8], [0x19a4c116,0xb8d2d0c8], [0x1e376c08,0x5141ab53], [0x2748774c,0xdf8eeb99], [0x34b0bcb5,0xe19b48a8], [0x391c0cb3,0xc5c95a63], [0x4ed8aa4a,0xe3418acb], [0x5b9cca4f,0x7763e373], [0x682e6ff3,0xd6b2b8a3], [0x748f82ee,0x5defb2fc], [0x78a5636f,0x43172f60], [0x84c87814,0xa1f0ab72], [0x8cc70208,0x1a6439ec], [0x90befffa,0x23631e28], [0xa4506ceb,0xde82bde9], [0xbef9a3f7,0xb2c67915], [0xc67178f2,0xe372532b], [0xca273ece,0xea26619c], [0xd186b8c7,0x21c0c207], [0xeada7dd6,0xcde0eb1e], [0xf57d4f7f,0xee6ed178], [0x06f067aa,0x72176fba], [0x0a637dc5,0xa2c898a6], [0x113f9804,0xbef90dae], [0x1b710b35,0x131c471b], [0x28db77f5,0x23047d84], [0x32caab7b,0x40c72493], [0x3c9ebe0a,0x15c9bebc], [0x431d67c4,0x9c100d4c], [0x4cc5d4be,0xcb3e42b6], [0x597f299c,0xfc657e2a], [0x5fcb6fab,0x3ad6faec], [0x6c44198c,0x4a475817]];
var IV512 = [[0x6a09e667,0xf3bcc908], [0xbb67ae85,0x84caa73b], [0x3c6ef372,0xfe94f82b], [0xa54ff53a,0x5f1d36f1], [0x510e527f,0xade682d1], [0x9b05688c,0x2b3e6c1f], [0x1f83d9ab,0xfb41bd6b], [0x5be0cd19,0x137e2179]];

function rotr32(x, n) { return (x >>> n) | (x << (32 - n)); }

function sha256Bytes(bytes) {
    var msg = bytes.slice();
    var len = msg.length;
    var bitHi = Math.floor(len * 8 / 4294967296) >>> 0;
    var bitLo = (len * 8) >>> 0;
    msg.push(0x80);
    while ((msg.length % 64) !== 56) msg.push(0);
    msg.push((bitHi >>> 24) & 255, (bitHi >>> 16) & 255, (bitHi >>> 8) & 255, bitHi & 255);
    msg.push((bitLo >>> 24) & 255, (bitLo >>> 16) & 255, (bitLo >>> 8) & 255, bitLo & 255);
    var h0=IV256[0], h1=IV256[1], h2=IV256[2], h3=IV256[3], h4=IV256[4], h5=IV256[5], h6=IV256[6], h7=IV256[7];
    var w = new Array(64);
    for (var off = 0; off < msg.length; off += 64) {
        for (var i = 0; i < 16; ++i) {
            var j = off + i * 4;
            w[i] = ((msg[j] << 24) | (msg[j+1] << 16) | (msg[j+2] << 8) | msg[j+3]) >>> 0;
        }
        for (var t = 16; t < 64; ++t) {
            var s0 = (rotr32(w[t-15], 7) ^ rotr32(w[t-15], 18) ^ (w[t-15] >>> 3)) >>> 0;
            var s1 = (rotr32(w[t-2], 17) ^ rotr32(w[t-2], 19) ^ (w[t-2] >>> 10)) >>> 0;
            w[t] = (w[t-16] + s0 + w[t-7] + s1) >>> 0;
        }
        var a=h0,b=h1,c=h2,d=h3,e=h4,f=h5,g=h6,h=h7;
        for (var r = 0; r < 64; ++r) {
            var S1 = (rotr32(e,6) ^ rotr32(e,11) ^ rotr32(e,25)) >>> 0;
            var ch = ((e & f) ^ ((~e) & g)) >>> 0;
            var t1 = (h + S1 + ch + K256[r] + w[r]) >>> 0;
            var S0 = (rotr32(a,2) ^ rotr32(a,13) ^ rotr32(a,22)) >>> 0;
            var maj = ((a & b) ^ (a & c) ^ (b & c)) >>> 0;
            var t2 = (S0 + maj) >>> 0;
            h=g; g=f; f=e; e=(d + t1) >>> 0; d=c; c=b; b=a; a=(t1 + t2) >>> 0;
        }
        h0=(h0+a)>>>0; h1=(h1+b)>>>0; h2=(h2+c)>>>0; h3=(h3+d)>>>0;
        h4=(h4+e)>>>0; h5=(h5+f)>>>0; h6=(h6+g)>>>0; h7=(h7+h)>>>0;
    }
    var out = [], hs = [h0,h1,h2,h3,h4,h5,h6,h7];
    for (var k = 0; k < 8; ++k) {
        out.push((hs[k]>>>24)&255, (hs[k]>>>16)&255, (hs[k]>>>8)&255, hs[k]&255);
    }
    return out;
}

// 64-bit word helpers using [hi, lo] unsigned 32-bit pairs
function w64Add(a, b) {
    var lo = (a[1] + b[1]) >>> 0;
    var carry = (lo >>> 0) < (a[1] >>> 0) ? 1 : 0;
    var hi = (a[0] + b[0] + carry) >>> 0;
    return [hi, lo];
}
function w64Rotr(a, n) {
    if (n >= 32) return [ (a[1] >>> (n - 32)) | (a[0] << (64 - n)), (a[0] >>> (n - 32)) | (a[1] << (64 - n)) ];
    return [ (a[0] >>> n) | (a[1] << (32 - n)), (a[1] >>> n) | (a[0] << (32 - n)) ];
}
function w64Shr(a, n) {
    if (n >= 32) return [ 0, (a[0] >>> (n - 32)) >>> 0 ];
    return [ (a[0] >>> n) >>> 0, ((a[1] >>> n) | (a[0] << (32 - n))) >>> 0 ];
}

function sha512Bytes(bytes) {
    var msg = bytes.slice();
    var len = msg.length;
    var bitHi = Math.floor(len * 8 / 4294967296) >>> 0;
    var bitLo = (len * 8) >>> 0;
    msg.push(0x80);
    while ((msg.length % 128) !== 112) msg.push(0);
    // 128-bit length: high 64 bits are zero for our sizes
    for (var z = 0; z < 8; ++z) msg.push(0);
    msg.push((bitHi >>> 24) & 255, (bitHi >>> 16) & 255, (bitHi >>> 8) & 255, bitHi & 255);
    msg.push((bitLo >>> 24) & 255, (bitLo >>> 16) & 255, (bitLo >>> 8) & 255, bitLo & 255);

    var H = [], i;
    for (i = 0; i < 8; ++i) H.push([IV512[i][0], IV512[i][1]]);
    var W = new Array(80);
    for (i = 0; i < 80; ++i) W[i] = [0, 0];

    for (var off = 0; off < msg.length; off += 128) {
        for (var t = 0; t < 16; ++t) {
            var j = off + t * 8;
            W[t][0] = ((msg[j]<<24)|(msg[j+1]<<16)|(msg[j+2]<<8)|msg[j+3]) >>> 0;
            W[t][1] = ((msg[j+4]<<24)|(msg[j+5]<<16)|(msg[j+6]<<8)|msg[j+7]) >>> 0;
        }
        for (var u = 16; u < 80; ++u) {
            var r15 = W[u-15];
            var s0 = [ (r15[0]>>>1 ^ r15[0]>>>7 ^ r15[0]>>>8), 0 ]; // compute properly below
            var s0a = [ (r15[1]>>>1)|(r15[0]<<31), (r15[0]>>>1)|(r15[1]<<31) ];
            var w15r = w64Rotr(r15, 1), w15s0 = w64Rotr(r15, 8), w15shr = w64Shr(r15, 7);
            s0 = [ (w15r[0]^w15s0[0]^w15shr[0])>>>0, (w15r[1]^w15s0[1]^w15shr[1])>>>0 ];
            var r2 = W[u-2];
            var w2r = w64Rotr(r2, 19), w2r61 = w64Rotr(r2, 61), w2shr = w64Shr(r2, 6);
            var s1 = [ (w2r[0]^w2r61[0]^w2shr[0])>>>0, (w2r[1]^w2r61[1]^w2shr[1])>>>0 ];
            var t16 = w64Add(w64Add(W[u-16], s0), w64Add(W[u-7], s1));
            W[u][0] = t16[0]; W[u][1] = t16[1];
        }
        var a=[H[0][0],H[0][1]], b=[H[1][0],H[1][1]], c=[H[2][0],H[2][1]], d=[H[3][0],H[3][1]],
            e=[H[4][0],H[4][1]], f=[H[5][0],H[5][1]], g=[H[6][0],H[6][1]], h=[H[7][0],H[7][1]];
        for (var k = 0; k < 80; ++k) {
            var e1 = w64Rotr(e, 14), e2 = w64Rotr(e, 18), e3 = w64Rotr(e, 41);
            var S1 = [(e1[0]^e2[0]^e3[0])>>>0, (e1[1]^e2[1]^e3[1])>>>0];
            var ch = [((e[0]&f[0])^((~e[0])&g[0]))>>>0, ((e[1]&f[1])^((~e[1])&g[1]))>>>0];
            var t1 = w64Add(w64Add(h, S1), w64Add(w64Add(ch, K512[k]), W[k]));
            var a1 = w64Rotr(a, 28), a2 = w64Rotr(a, 34), a3 = w64Rotr(a, 39);
            var S0 = [(a1[0]^a2[0]^a3[0])>>>0, (a1[1]^a2[1]^a3[1])>>>0];
            var maj = [((a[0]&b[0])^(a[0]&c[0])^(b[0]&c[0]))>>>0, ((a[1]&b[1])^(a[1]&c[1])^(b[1]&c[1]))>>>0];
            var t2 = w64Add(S0, maj);
            h=g; g=f; f=e; e=w64Add(d, t1); d=c; c=b; b=a; a=w64Add(t1, t2);
        }
        var vals = [a,b,c,d,e,f,g,h];
        for (var m = 0; m < 8; ++m) H[m] = w64Add(H[m], vals[m]);
    }
    var out = [];
    for (var q = 0; q < 8; ++q) {
        var x = H[q][0], y = H[q][1];
        out.push((x>>>24)&255, (x>>>16)&255, (x>>>8)&255, x&255, (y>>>24)&255, (y>>>16)&255, (y>>>8)&255, y&255);
    }
    return out;
}

function bytesToHex(b) {
    var s = "", hx = "0123456789abcdef";
    for (var i = 0; i < b.length; ++i) s += hx.charAt(b[i] >>> 4) + hx.charAt(b[i] & 15);
    return s;
}
function hexToBytes(hex) {
    var out = [], s = String(hex).replace(/[^0-9a-fA-F]/g, "");
    for (var i = 0; i + 1 < s.length; i += 2) out.push(parseInt(s.substr(i, 2), 16));
    return out;
}
var B64_CHARS = "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/";
function base64FromBytes(bytes) {
    var out = [], i, n = bytes.length;
    for (i = 0; i < n; i += 3) {
        var b0 = bytes[i] & 255, b1 = (i+1<n ? bytes[i+1] : 0) & 255, b2 = (i+2<n ? bytes[i+2] : 0) & 255;
        var v = (b0 << 16) | (b1 << 8) | b2;
        out.push(B64_CHARS.charAt((v>>>18)&63) + B64_CHARS.charAt((v>>>12)&63) +
                 ((i+1<n) ? B64_CHARS.charAt((v>>>6)&63) : "=") + ((i+2<n) ? B64_CHARS.charAt(v&63) : "="));
    }
    return out.join("");
}
function bytesFromBase64(str) {
    var s = String(str || "").replace(/[^A-Za-z0-9+/=]/g, "");
    var rev = {}, i;
    for (i = 0; i < 64; ++i) rev[B64_CHARS.charAt(i)] = i;
    var out = [];
    for (i = 0; i + 1 < s.length; i += 4) {
        var c0 = rev[s.charAt(i)], c1 = rev[s.charAt(i+1)];
        if (c0 === undefined || c1 === undefined) break;
        var v = (c0 << 18) | (c1 << 12);
        var c2 = s.charAt(i+2) === "=" ? 0 : rev[s.charAt(i+2)];
        var c3 = s.charAt(i+3) === "=" ? 0 : rev[s.charAt(i+3)];
        v |= (c2 << 6) | c3;
        out.push((v >>> 16) & 255);
        if (s.charAt(i+2) !== "=") out.push((v >>> 8) & 255);
        if (s.charAt(i+3) !== "=") out.push(v & 255);
    }
    return out;
}

function utf8Bytes(str) {
    var s = String(str), out = [];
    for (var i = 0; i < s.length; ++i) {
        var c = s.charCodeAt(i);
        if (c < 0x80) out.push(c);
        else if (c < 0x800) out.push(0xc0 | (c >>> 6), 0x80 | (c & 63));
        else if (c >= 0xd800 && c <= 0xdbff && i + 1 < s.length) {
            var c2 = s.charCodeAt(++i);
            var u = 0x10000 + ((c - 0xd800) << 10) + (c2 - 0xdc00);
            out.push(0xf0 | (u >>> 18), 0x80 | ((u >>> 12) & 63), 0x80 | ((u >>> 6) & 63), 0x80 | (u & 63));
        } else out.push(0xe0 | (c >>> 12), 0x80 | ((c >>> 6) & 63), 0x80 | (c & 63));
    }
    return out;
}

// ---- Ed25519 field arithmetic (16-bit limbs, mod 2^255-19) ----
var gf = function(a) {
    var r = new Array(16), i;
    for (i = 0; i < 16; ++i) r[i] = (a && a[i]) ? a[i] : 0;
    return r;
};
var GF0 = gf([0]), GF1 = gf([1]);
function gfFromBigHex(hex) {
    var be = hexToBytes(hex), le = [], o = [], i;
    for (i = 0; i < 32; ++i) le.push(be[31 - i] || 0);
    for (i = 0; i < 16; ++i) o.push(le[2*i] + (le[2*i+1] << 8));
    return gf(o);
}
function car25519(o) {
    var c, i;
    for (i = 0; i < 16; ++i) {
        o[i] += 65536;
        c = Math.floor(o[i] / 65536);
        o[(i+1)*(i<15?1:0)] += c - 1 + 37 * (c - 1) * (i === 15 ? 1 : 0);
        o[i] -= c * 65536;
    }
}
function sel25519(p, q, b) {
    var t, c = ~(b - 1);
    for (var i = 0; i < 16; ++i) {
        t = c & (p[i] ^ q[i]);
        p[i] ^= t; q[i] ^= t;
    }
}
function pack25519(o, n) {
    var m = gf(), t = gf(n), i, b;
    car25519(t); car25519(t); car25519(t);
    for (var j = 0; j < 2; ++j) {
        m[0] = t[0] - 0xffed;
        for (i = 1; i < 15; ++i) {
            m[i] = t[i] - 0xffff - ((m[i-1] >> 16) & 1);
            m[i-1] &= 0xffff;
        }
        m[15] = t[15] - 0x7fff - ((m[14] >> 16) & 1);
        b = (m[15] >> 16) & 1;
        m[14] &= 0xffff;
        sel25519(t, m, 1 - b);
    }
    for (i = 0; i < 16; ++i) {
        o[2*i] = t[i] & 0xff;
        o[2*i+1] = (t[i] >> 8) & 0xff;
    }
}
function neq25519(a, b) {
    var c = [], d = [];
    pack25519(c, a); pack25519(d, b);
    for (var i = 0; i < 32; ++i) if (c[i] !== d[i]) return 1;
    return 0;
}
function par25519(a) {
    var d = []; pack25519(d, a); return d[0] & 1;
}
function unpack25519(o, n) {
    for (var i = 0; i < 16; ++i) o[i] = n[2*i] + (n[2*i+1] << 8);
    o[15] &= 0x7fff;
}
function A(o, a, b) { for (var i = 0; i < 16; ++i) o[i] = a[i] + b[i]; }
function Z(o, a, b) { for (var i = 0; i < 16; ++i) o[i] = a[i] - b[i]; }
function M(o, a, b) {
    var t = new Array(31), i, j;
    for (i = 0; i < 31; ++i) t[i] = 0;
    for (i = 0; i < 16; ++i) for (j = 0; j < 16; ++j) t[i+j] += a[i] * b[j];
    for (i = 0; i < 15; ++i) t[i] += 38 * t[i+16];
    for (i = 0; i < 16; ++i) o[i] = t[i];
    car25519(o); car25519(o);
}
function S(o, a) { M(o, a, a); }
function inv25519(o, i) {
    var c = gf(i), a;
    for (a = 253; a >= 0; --a) {
        S(c, c);
        if (a !== 2 && a !== 4) M(c, c, i);
    }
    set25519(o, c);
}
function set25519(r, a) { for (var i = 0; i < 16; ++i) r[i] = a[i]; }
function edAdd(p, q) {
    var a=gf(), b=gf(), c=gf(), d=gf(), e=gf(), f=gf(), g=gf(), h=gf(), t=gf();
    Z(a, p[1], p[0]); Z(t, q[1], q[0]); M(a, a, t);
    A(b, p[0], p[1]); A(t, q[0], q[1]); M(b, b, t);
    M(c, p[3], q[3]); M(c, c, ED_D2);
    M(d, p[2], q[2]); A(d, d, d);
    Z(e, b, a); Z(f, d, c); A(g, d, c); A(h, b, a);
    M(p[0], e, f); M(p[1], h, g); M(p[2], g, f); M(p[3], e, h);
}
function cswap(p, q, b) {
    for (var i = 0; i < 4; ++i) sel25519(p[i], q[i], b);
}
function scalarbase(p, s) {
    var acc = [gf(GF0), gf(GF1), gf(GF1), gf(GF0)];
    var base = [gf(ED_BX), gf(ED_BY), gf(GF1), gf()];
    M(base[3], ED_BX, ED_BY);
    for (var i = 255; i >= 0; --i) {
        edAdd(acc, acc);
        if (((s[(i >> 3)] >> (i & 7)) & 1) === 1) edAdd(acc, base);
    }
    for (var j = 0; j < 4; ++j) set25519(p[j], acc[j]);
}
// Clean byte-array mod L (little-endian), simple and exact for <= 64-byte inputs
var L_LE = hexToBytes("edd3f55c1a631258d69cf7a2def9de1400000000000000000000000000000010");
function cmpLe32(a, b) {
    for (var i = 31; i >= 0; --i) {
        if (a[i] > b[i]) return 1;
        if (a[i] < b[i]) return -1;
    }
    return 0;
}
function subLe(a, b) {
    var out = [], borrow = 0;
    for (var i = 0; i < 32; ++i) {
        var v = a[i] - b[i] - borrow;
        if (v < 0) { v += 256; borrow = 1; } else borrow = 0;
        out.push(v);
    }
    return out;
}
function modLFromBytesLE(bytesLE) {
    var rem = [0], i, bit;
    for (var pos = bytesLE.length - 1; pos >= 0; --pos) {
        var byteVal = bytesLE[pos];
        for (bit = 7; bit >= 0; --bit) {
            // rem = rem * 2 + bitVal
            var carry = (byteVal >> bit) & 1;
            for (i = 0; i < rem.length; ++i) {
                var v = rem[i] * 2 + carry;
                rem[i] = v & 255; carry = v >>> 8;
            }
            if (carry) rem.push(carry);
            while (rem.length < 32) rem.push(0);
            if (rem.length > 32) rem = rem.slice(0, 32);
            if (cmpLe32(rem, L_LE) >= 0) rem = subLe(rem, L_LE);
        }
    }
    while (rem.length < 32) rem.push(0);
    return rem.slice(0, 32);
}
function scMul(a, b) {
    var prod = new Array(64), i, j;
    for (i = 0; i < 64; ++i) prod[i] = 0;
    for (i = 0; i < 32; ++i) for (j = 0; j < 32; ++j) prod[i+j] += a[i] * b[j];
    for (i = 0; i < 63; ++i) {
        prod[i+1] += Math.floor(prod[i] / 256);
        prod[i] &= 255;
    }
    return modLFromBytesLE(prod);
}
function scAdd(a, b) {
    var sum = new Array(64), i, carry = 0;
    for (i = 0; i < 64; ++i) sum[i] = 0;
    for (i = 0; i < 32; ++i) {
        var v = a[i] + b[i] + carry;
        sum[i] = v & 255; carry = v >>> 8;
    }
    sum[32] = carry;
    return modLFromBytesLE(sum);
}

var ED_D = gfFromBigHex("52036cee2b6ffe738cc740797779e89800700a4d4141d8ab75eb4dca135978a3");
var ED_D2 = gf(); A(ED_D2, ED_D, ED_D);
var ED_BX = gfFromBigHex("216936d3cd6e53fec0a4e231fdd6dc5c692cc7609525a7b2c9562d608f25d51a");
var ED_BY = gfFromBigHex("6666666666666666666666666666666666666666666666666666666666666658");

function packPoint(p) {
    var inv = gf(), x = gf(), y = gf(), buf = new Array(32), i;
    inv25519(inv, p[2]); M(x, p[0], inv); M(y, p[1], inv);
    pack25519(buf, y);
    buf[31] |= (par25519(x) << 7);
    return buf.slice(0, 32);
}
function ed25519KeyFromSeed(seed) {
    var h = sha512Bytes(seed), s = [], i;
    for (i = 0; i < 32; ++i) s.push(h[i]);
    s[0] &= 248; s[31] &= 127; s[31] |= 64;
    var p = [gf(), gf(), gf(), gf()];
    scalarbase(p, s);
    var pk = packPoint(p);
    return { seed: seed.slice(0, 32), scalar: s, prefix: h.slice(32, 64), publicKey: pk, publicHex: bytesToHex(pk) };
}
function ed25519SignBytes(msg, kp) {
    var m1 = kp.prefix.concat(msg);
    var rHash = sha512Bytes(m1);
    var r = modLFromBytesLE(rHash);
    var Rp = [gf(), gf(), gf(), gf()];
    scalarbase(Rp, r);
    var R = packPoint(Rp);
    var hram = sha512Bytes(R.concat(kp.publicKey).concat(msg));
    var k = modLFromBytesLE(hram);
    var Sbytes = scAdd(r, scMul(k, kp.scalar));
    return R.concat(Sbytes);
}

// ==== 插件开发工作台（插件开发工作台 5 大核心模块）====
// 纯 JS 插件：模板生成 / 内嵌编辑与热重载 / 20 项权限面板 / 代理 ctx 实时预览与报错日志 / 打包自签本地源

var PERMISSION_CATALOG = [
    { id: "instances.read", title: "读取实例列表", desc: "获取已安装实例的名称、游戏版本与加载器（不含账号令牌）", risk: "normal" },
    { id: "game.launch", title: "启动游戏", desc: "调用启动器启动指定的游戏实例", risk: "normal" },
    { id: "account.read", title: "读取当前账号昵称", desc: "读取当前选中账号的名称（不包含登录令牌）", risk: "normal" },
    { id: "shell.openUrl", title: "打开外部链接", desc: "在系统默认浏览器中打开 http / https 链接", risk: "normal" },
    { id: "game.control", title: "查看与终止运行中的游戏", desc: "查询实例是否正在运行并关闭指定实例的游戏进程", risk: "sensitive" },
    { id: "instances.open", title: "打开实例文件夹", desc: "在系统文件管理器中打开实例目录或其常用子目录（存档、Mod、截图等）", risk: "normal" },
    { id: "mods.read", title: "读取实例 Mod 列表", desc: "获取指定实例已安装 Mod 的文件名、名称、版本与启用状态", risk: "normal" },
    { id: "mods.manage", title: "管理实例 Mod 与 Mod 文件夹", desc: "启用/禁用指定 Mod 文件，并在文件管理器中打开实例的 Mod 目录", risk: "sensitive" },
    { id: "accounts.manage", title: "读取并切换账号", desc: "查看账号昵称/类型列表（不含令牌）并切换当前选中的启动账号", risk: "sensitive" },
    { id: "launch.hook", title: "注册启动参数钩子", desc: "在游戏启动前注入 JVM 参数、游戏参数与环境变量，或拦截本次启动", risk: "sensitive" },
    { id: "ui.declare", title: "声明插件界面", desc: "注册插件自己的侧边栏页面，或在实例菜单、Mod 工具栏等插槽挂载声明式界面", risk: "normal" },
    { id: "pages.override", title: "替换启动器内置页面", desc: "将内置页面（如下载、诊断等）替换为插件界面；可随时恢复内置页面", risk: "high" },
    { id: "network.http", title: "发起网络请求与下载", desc: "向任意网络地址发送 HTTP 请求或下载文件", risk: "sensitive" },
    { id: "process.manage", title: "运行与管理外部程序", desc: "启动外部程序或子进程、发送指令、读取输出并终止进程", risk: "high" },
    { id: "secrets.use", title: "读写插件密钥库", desc: "以加密方式保存和读取插件密钥（如 API Key）", risk: "sensitive" },
    { id: "files.instanceWrite", title: "读写实例文件与压缩包", desc: "读取指定实例目录内文件，并在实例目录内写入文件或生成 ZIP 包", risk: "sensitive" },
    { id: "ai.request", title: "调用 AI 模型接口", desc: "使用配置的 OpenAI 兼容接口发送对话请求，可能消耗 API 额度", risk: "sensitive" },
    { id: "crash.analyze", title: "参与崩溃诊断分析", desc: "在游戏异常退出时读取崩溃摘要与日志尾部，提供诊断建议", risk: "normal" },
    { id: "network.listen", title: "启动本地网站与网络服务", desc: "在本机或局域网监听端口，提供 HTTP / WebSocket 网站服务", risk: "high" },
    { id: "files.fullAccess", title: "读写本机任意文件", desc: "突破实例目录限制，读写本机磁盘任意位置的文件与目录（仅限完全信任的插件）", risk: "high" }
];

var RISK_META = {
    normal: { label: "普通", tone: "green" },
    sensitive: { label: "敏感", tone: "amber" },
    high: { label: "高风险", tone: "danger" }
};

function validPluginId(id) {
    return /^[a-z0-9][a-z0-9_-]{1,63}$/.test(String(id || ""));
}

function validSemver(v) {
    return /^\d+\.\d+\.\d+$/.test(String(v || ""));
}

function cloneObj(o) {
    var out = {}, k;
    for (k in o) if (Object.prototype.hasOwnProperty.call(o, k)) out[k] = o[k];
    return out;
}

function selectedPermsFromMap(map) {
    var out = [];
    for (var i = 0; i < PERMISSION_CATALOG.length; ++i) {
        var id = PERMISSION_CATALOG[i].id;
        if (map && map[id]) out.push(id);
    }
    return out;
}

function permMapFromList(list) {
    var map = {};
    if (list) {
        for (var i = 0; i < list.length; ++i) map[String(list[i])] = true;
    }
    return map;
}

function buildManifestObject(opts) {
    return {
        id: String(opts.id || "my-plugin"),
        name: String(opts.name || "我的插件"),
        version: String(opts.version || "1.0.0"),
        author: String(opts.author || "local-dev"),
        description: String(opts.description || "通过插件开发工作台创建的插件"),
        subtitle: String(opts.subtitle || "插件开发工作台生成"),
        icon: "plug",
        minAppVersion: String(opts.minAppVersion || "1.0.0"),
        permissions: (opts.permissions || []).slice(),
        main: "main.js"
    };
}

function buildTemplateCode(opts) {
    var title = JSON.stringify(String(opts.name || "我的插件"));
    var subtitle = JSON.stringify(String(opts.description || "工作台生成的插件"));
    var useInstances = !!(opts.permissions && opts.permissions.indexOf("instances.read") >= 0);
    var lines = [];
    lines.push("// " + String(opts.name || "我的插件") + " — 由插件开发工作台生成");
    lines.push("function apply(ctx) {");
    lines.push("    var count = 0;");
    lines.push("    var pageHandle = \"\";");
    lines.push("    function renderTree() {");
    lines.push("        var children = [{");
    lines.push("            type: \"card\", title: " + title + ", spacing: 10,");
    lines.push("            children: [");
    lines.push("                { type: \"text\", text: " + subtitle + ", tone: \"muted\", size: 13 },");
    lines.push("                { type: \"text\", key: \"counter-text\", text: \"按钮已点击 \" + count + \" 次\", size: 15, bold: true },");
    lines.push("                { type: \"row\", spacing: 8, children: [");
    lines.push("                    { type: \"button\", text: \"点我测试\", variant: \"primary\", compact: true, onClick: function () {");
    lines.push("                        count += 1;");
    lines.push("                        if (ctx.ui.patchNode) ctx.ui.patchNode(pageHandle, \"counter-text\", { text: \"按钮已点击 \" + count + \" 次\" });");
    lines.push("                        else ctx.ui.update(pageHandle);");
    lines.push("                        ctx.logger.info(\"计数更新为 \" + count);");
    lines.push("                    } },");
    lines.push("                    { type: \"badge\", text: \"运行正常\", tone: \"green\" }");
    lines.push("                ] }");
    lines.push("            ]");
    lines.push("        }];");
    if (useInstances) {
        lines.push("        var list = (ctx.hasPermission(\"instances.read\") && ctx.instances) ? ctx.instances.list() : [];");
        lines.push("        children.push({ type: \"card\", title: \"实例列表（instances.read）\", children: [");
        lines.push("            { type: \"text\", text: list.length > 0 ? (\"当前共 \" + list.length + \" 个实例，首个：\" + (list[0].name || list[0].id)) : \"暂无已安装实例\", tone: \"muted\" }");
        lines.push("        ] });");
    }
    lines.push("        return { type: \"column\", spacing: 12, children: children };");
    lines.push("    }");
    lines.push("    pageHandle = ctx.ui.registerPage({");
    lines.push("        id: \"main\",");
    lines.push("        title: " + title + ",");
    lines.push("        subtitle: \"工作台示例页面\",");
    lines.push("        icon: \"plug\",");
    lines.push("        group: \"plugins\",");
    lines.push("        render: renderTree");
    lines.push("    });");
    lines.push("}");
    lines.push("module.exports = { apply: apply };");
    return lines.join("\n") + "\n";
}

// 将预览树整理为可安全交给真实插件 UI 渲染的纯声明节点（回调统一包裹 try/catch）
function sanitizePreviewTree(node, hooks, depth, budget) {
    if (depth > 10 || budget.count <= 0 || !node || typeof node !== "object") return null;
    budget.count -= 1;
    var allowed = {
        column: 1, row: 1, card: 1, tabs: 1, divider: 1, spacer: 1, text: 1, badge: 1,
        callout: 1, button: 1, input: 1, textarea: 1, number: 1, select: 1, switch: 1,
        progress: 1, logView: 1
    };
    var t = String(node.type || "text");
    if (!allowed[t]) t = "text";
    var out = { type: t };
    if (node.key !== undefined) out.key = String(node.key).slice(0, 80);
    var props = ["title", "text", "size", "bold", "tone", "wrap", "variant", "compact", "enabled",
                 "value", "placeholder", "secret", "live", "height", "label", "checked", "lines",
                 "maxLines", "spacing", "padding", "running", "visible", "fillWidth", "options"];
    for (var i = 0; i < props.length; ++i) {
        var k = props[i];
        if (node[k] !== undefined && typeof node[k] !== "function") {
            try { out[k] = JSON.parse(JSON.stringify(node[k])); } catch (e) { out[k] = String(node[k]); }
        }
    }
    if (t === "tabs" && Array.isArray(node.items)) {
        out.items = [];
        for (var j = 0; j < Math.min(20, node.items.length); ++j)
            out.items.push({ title: String(node.items[j].title || node.items[j]).slice(0, 40) });
    }
    if (t === "logView") {
        var srcLines = Array.isArray(node.lines) ? node.lines : [];
        out.lines = [];
        for (var l = Math.max(0, srcLines.length - 200); l < srcLines.length; ++l)
            out.lines.push(String(srcLines[l]).slice(0, 4000));
        out.height = Number(out.height) || 180;
    }
    var cbs = { button: ["onClick"], input: ["onChange", "onSubmit"], textarea: ["onChange", "onSubmit"],
                number: ["onChange"], select: ["onChange"], switch: ["onChange"], tabs: ["onChange"] };
    var cbFields = cbs[t] || [];
    for (var c = 0; c < cbFields.length; ++c) {
        var f = cbFields[c], fn = node[f];
        if (typeof fn === "function") out[f] = hooks.wrapUserCallback(fn, t + "." + f);
    }
    if (t !== "logView" && t !== "divider" && t !== "spacer" && Array.isArray(node.children)) {
        out.children = [];
        for (var m = 0; m < Math.min(300, node.children.length); ++m) {
            var child = sanitizePreviewTree(node.children[m], hooks, depth + 1, budget);
            if (child) out.children.push(child);
        }
    }
    return out;
}

function applyPatchesToTree(rootNode, patchList) {
    function walk(n) {
        if (!n || typeof n !== "object") return;
        if (n.key !== undefined) {
            for (var i = 0; i < patchList.length; ++i) {
                var p = patchList[i];
                if (String(p.key) === String(n.key)) {
                    for (var k in p.props) if (k !== "key" && k !== "type") n[k] = p.props[k];
                }
            }
        }
        if (Array.isArray(n.children)) for (var j = 0; j < n.children.length; ++j) walk(n.children[j]);
    }
    walk(rootNode);
    return rootNode;
}

function findInTreeByKey(rootNode, key) {
    if (!rootNode || typeof rootNode !== "object") return null;
    if (rootNode.key !== undefined && String(rootNode.key) === String(key)) return rootNode;
    if (Array.isArray(rootNode.children)) {
        for (var i = 0; i < rootNode.children.length; ++i) {
            var f = findInTreeByKey(rootNode.children[i], key);
            if (f) return f;
        }
    }
    return null;
}

function apply(ctx) {
    var state = {
        targetId: String(ctx.storage.get("targetId", "my-plugin") || "my-plugin"),
        pluginName: String(ctx.storage.get("pluginName", "我的第一个插件") || "我的第一个插件"),
        pluginDesc: String(ctx.storage.get("pluginDesc", "通过插件开发工作台生成的示例插件") || ""),
        pluginVer: String(ctx.storage.get("pluginVer", "1.0.0") || "1.0.0"),
        perms: permMapFromList(["ui.declare", "instances.read"]),
        code: "",
        serverPort: Number(ctx.storage.get("serverPort", 18765) || 18765)
    };
    if (ctx.storage.get("permsJson", "")) {
        try { state.perms = permMapFromList(JSON.parse(String(ctx.storage.get("permsJson")))); } catch (e) {}
    }
    state.code = buildTemplateCode({ name: state.pluginName, description: state.pluginDesc, permissions: selectedPermsFromMap(state.perms) });

    var pageHandle = "";
    var logLines = [];
    var lastSourceUrl = String(ctx.storage.get("sourceUrl", "") || "");
    var lastPackPath = "";
    var lastPackSig = "";
    var lastPackSha = "";
    var lastPubHex = "";
    var serverId = "workbench-local-source";
    var localServerInfo = null;
    var previewTimer = 0;
    var previewGen = 0;
    var previewDisposers = [];
    var previewInvokeWrap = null;
    var pv = {
        page: null, dialog: null, lastTree: null, lastDialogTree: null,
        patchList: [], logBufs: {}, storage: {}, vfs: {}
    };

    function nowText() {
        var d = new Date();
        function pad(n) { return n < 10 ? "0" + n : "" + n; }
        return pad(d.getHours()) + ":" + pad(d.getMinutes()) + ":" + pad(d.getSeconds());
    }

    function addLog(level, msg) {
        var line = "[" + nowText() + "] [" + level + "] " + String(msg);
        logLines.push(line);
        if (logLines.length > 1000) logLines = logLines.slice(logLines.length - 1000);
        if (pageHandle) {
            try { ctx.ui.appendLog(pageHandle, "workbench-log", line, 1000); } catch (e) {}
        }
    }
    function info(msg) { addLog("INFO", msg); }
    function okLog(msg) { addLog("OK", msg); }
    function errLog(msg) { addLog("ERR", msg); }

    function saveSettings() {
        ctx.storage.set("targetId", state.targetId);
        ctx.storage.set("pluginName", state.pluginName);
        ctx.storage.set("pluginDesc", state.pluginDesc);
        ctx.storage.set("pluginVer", state.pluginVer);
        ctx.storage.set("serverPort", state.serverPort);
        ctx.storage.set("permsJson", JSON.stringify(selectedPermsFromMap(state.perms)));
        if (lastSourceUrl) ctx.storage.set("sourceUrl", lastSourceUrl);
    }

    function selectedPerms() { return selectedPermsFromMap(state.perms); }

    function manifestDraft() {
        return buildManifestObject({
            id: state.targetId, name: state.pluginName, version: state.pluginVer,
            description: state.pluginDesc, permissions: selectedPerms(), minAppVersion: "1.0.0"
        });
    }

    function patchProp(key, props) {
        if (!pageHandle) return;
        try { ctx.ui.patchNode(pageHandle, key, props); } catch (e) {}
    }

    function riskSummaryText() {
        var perms = selectedPerms(), high = 0, sens = 0;
        for (var i = 0; i < perms.length; ++i) {
            var r = "normal";
            for (var j = 0; j < PERMISSION_CATALOG.length; ++j)
                if (PERMISSION_CATALOG[j].id === perms[i]) r = PERMISSION_CATALOG[j].risk;
            if (r === "high") high += 1; else if (r === "sensitive") sens += 1;
        }
        return "已勾选 " + perms.length + " / 20 项权限（敏感 " + sens + " 项，高风险 " + high + " 项）" +
            (high > 0 ? " — 高风险权限请确认目标插件确实需要" : "");
    }

    function permRows() {
        var rows = [];
        for (var i = 0; i < PERMISSION_CATALOG.length; ++i) {
            (function (item) {
                var meta = RISK_META[item.risk] || RISK_META.normal;
                rows.push({
                    type: "card", padding: 10, spacing: 6,
                    children: [
                        { type: "row", spacing: 8, children: [
                            { type: "text", text: item.title, size: 13, bold: true },
                            { type: "badge", text: meta.label + " · " + item.risk, tone: meta.tone },
                            { type: "text", text: item.id, tone: "accent", size: 12 }
                        ] },
                        { type: "text", text: item.desc, tone: "muted", size: 12 },
                        { type: "switch", label: state.perms[item.id] ? "已启用" : "未启用", checked: !!state.perms[item.id],
                          onChange: function (checked) {
                              state.perms[item.id] = !!checked;
                              saveSettings();
                              patchProp("perm-summary", { text: riskSummaryText() });
                              info("权限 " + item.id + " -> " + (checked ? "勾选" : "取消勾选"));
                          } }
                    ]
                });
            })(PERMISSION_CATALOG[i]);
        }
        return rows;
    }

    function applyPermsToTarget() {
        var id = String(state.targetId).trim();
        if (!validPluginId(id)) {
            errLog("权限同步失败：插件 id「" + id + "」不合法（需 2~64 位小写字母/数字/短横线/下划线，首字符字母或数字）");
            return { ok: false, error: "插件 id 不合法" };
        }
        var targetDir = ctx.dev.pluginsDir() + "/" + id;
        var r = ctx.dev.syncPermissions(id, selectedPerms());
        if (!r || !r.ok) {
            errLog("权限同步失败（目标目录需已存在且已写入 plugin.json）：" + ((r && r.error) || "未知错误"));
            return r || { ok: false };
        }
        okLog("已同步授予权限并重启插件「" + id + "」运行时：" + selectedPerms().join(", "));
        return r;
    }

    function writePluginFiles(codeText, manifest) {
        var id = String(manifest.id);
        if (!validPluginId(id)) return { ok: false, error: "插件 id 不合法：" + id };
        if (!validSemver(manifest.version)) return { ok: false, error: "版本号需形如 1.0.0" };
        var dir = ctx.dev.pluginsDir() + "/" + id;
        ctx.fs.makeDir(dir);
        var mJson = JSON.stringify(manifest, null, 2) + "\n";
        var w1 = ctx.fs.writeText(dir + "/plugin.json", mJson);
        if (!w1 || !w1.ok) return { ok: false, error: "写入 plugin.json 失败：" + ((w1 && w1.error) || "") };
        var w2 = ctx.fs.writeText(dir + "/main.js", String(codeText));
        if (!w2 || !w2.ok) return { ok: false, error: "写入 main.js 失败：" + ((w2 && w2.error) || "") };
        return { ok: true, dir: dir };
    }

    // ---------- 预览沙箱：代理 ctx ----------
    function disposePreviewRuntime() {
        previewGenerationInc();
        if (previewTimer) { clearTimeout(previewTimer); previewTimer = 0; }
        for (var i = 0; i < previewDisposers.length; ++i) {
            try { if (typeof previewDisposers[i] === "function") previewDisposers[i](); } catch (e) {}
        }
        previewDisposers = [];
    }
    function previewGenerationInc() { previewGen += 1; return previewGen; }

    function runPreview(manual) {
        disposePreviewRuntime();
        var gen = previewGen;
        pv = { page: null, dialog: null, lastTree: null, lastDialogTree: null, patchList: [], logBufs: {}, storage: {}, vfs: {} };
        pv.vfs["/plugin.json"] = JSON.stringify(manifestDraft(), null, 2);
        pv.vfs["/main.js"] = state.code;

        var capturedTimers = [];
        var origSetTimeout = setTimeout, origClearTimeout = clearTimeout;
        var origSetInterval = setInterval, origClearInterval = clearInterval;
        var origConsole = console;

        function wrapTimerFn(fn, kind, repeat) {
            return function () {
                if (gen !== previewGen) return;
                try {
                    installPreviewGlobals();
                    return fn.apply(null, arguments);
                } catch (e) {
                    errLog("[预览异常][" + kind + "] " + errText(e));
                } finally {
                    restorePreviewGlobals();
                }
            };
        }

        function installPreviewGlobals() {
            setTimeout = function (fn, ms) {
                if (typeof fn !== "function") return 0;
                var id = origSetTimeout(wrapTimerFn(fn, "setTimeout", false), Number(ms) || 0);
                capturedTimers.push(id);
                return id;
            };
            setInterval = function (fn, ms) {
                if (typeof fn !== "function") return 0;
                var id = origSetInterval(wrapTimerFn(fn, "setInterval", true), Math.max(50, Number(ms) || 1000));
                capturedTimers.push(id);
                return id;
            };
            clearTimeout = function (id) { origClearTimeout(id); };
            clearInterval = function (id) { origClearInterval(id); };
            function clog(lv) {
                return function () {
                    var parts = [];
                    for (var i = 0; i < arguments.length; ++i) {
                        try { parts.push(typeof arguments[i] === "string" ? arguments[i] : JSON.stringify(arguments[i])); }
                        catch (e) { parts.push(String(arguments[i])); }
                    }
                    if (lv === "error") errLog("[预览 console.error] " + parts.join(" "));
                    else info("[预览 console." + lv + "] " + parts.join(" "));
                };
            }
            console = { log: clog("log"), info: clog("info"), warn: clog("warn"), error: clog("error") };
        }
        function restorePreviewGlobals() {
            setTimeout = origSetTimeout; clearTimeout = origClearTimeout;
            setInterval = origSetInterval; clearInterval = origClearInterval;
            console = origConsole;
        }

        previewInvokeWrap = function (fn, args) {
            installPreviewGlobals();
            try { return fn.apply(null, args); } finally { restorePreviewGlobals(); }
        };

        // 清理时同时清理预览代码注册的定时器
        previewDisposers.push(function () {
            for (var i = 0; i < capturedTimers.length; ++i) {
                try { origClearTimeout(capturedTimers[i]); origClearInterval(capturedTimers[i]); } catch (e) {}
            }
        });

        var proxyCtx = makePreviewProxyCtx(gen);

        try {
            installPreviewGlobals();
            // 用 Function 构造隔离作用域，避免污染工作台全局变量
            var factory = new Function("module", "exports", "require", String(state.code || "") + "\n;return (typeof apply === \"function\" ? apply : null);");
            var mod = { exports: {} };
            var req = function (name) {
                errLog("[预览沙箱] require(\"" + String(name) + "\") 不可用：插件请使用单文件 main.js 并通过 ctx API 开发");
                return {};
            };
            var localApply = factory.call(mod.exports, mod, mod.exports, req);
            var applyFn = null;
            if (mod.exports && typeof mod.exports.apply === "function") applyFn = mod.exports.apply;
            else if (typeof mod.exports === "function") applyFn = mod.exports;
            else if (typeof localApply === "function") applyFn = localApply;
            if (!applyFn) throw new Error("main.js 未导出 apply(ctx)：请声明 function apply(ctx){...} 或 module.exports = { apply }");
            var ret = applyFn.call(proxyCtx, proxyCtx);
            if (typeof ret === "function") previewDisposers.push(ret);
            info((manual ? "手动执行预览" : "自动预览") + "完成：已加载目标脚本");
        } catch (err) {
            errLog("[预览 JS 异常] " + errText(err));
        } finally {
            restorePreviewGlobals();
        }

        try {
            if (pv.page && typeof pv.page.render === "function") {
                pv.lastTree = pv.page.render();
                if (pv.patchList.length) applyPatchesToTree(pv.lastTree, pv.patchList);
            } else {
                pv.lastTree = null;
            }
            if (pv.dialog && typeof pv.dialog.render === "function") {
                pv.lastDialogTree = pv.dialog.render();
            } else pv.lastDialogTree = null;
        } catch (renderErr) {
            errLog("[预览 render 异常] " + errText(renderErr));
            pv.lastTree = null;
        }
        refreshPreviewDisplay();
        patchProp("editor-status", {
            text: "预览状态：" + (pv.lastTree ? "渲染成功" : "未生成页面（脚本异常或错误见下方日志）") +
                  " · 编辑器缓冲 " + state.code.length + " 字符"
        });
    }

    function errText(e) {
        if (!e) return "未知错误";
        var m = e.message !== undefined ? String(e.message) : String(e);
        var st = e.stack ? String(e.stack) : "";
        var full = m + (st && st.indexOf(m) < 0 ? " (" + st + ")" : "");
        return full.length > 600 ? full.slice(0, 600) + "..." : full;
    }

    function wrapUserCallback(fn, label) {
        var gen = previewGen;
        return function () {
            if (gen !== previewGen) return;
            var args = Array.prototype.slice.call(arguments);
            try {
                // 回调执行期间临时把 console 错误与定时器导到预览沙箱
                var ret;
                if (previewInvokeWrap) ret = previewInvokeWrap(fn, args);
                else ret = fn.apply(null, args);
                setTimeout(function () {
                    if (gen !== previewGen) return;
                    try {
                        if (pv.page && typeof pv.page.render === "function") {
                            var t = pv.page.render();
                            pv.lastTree = applyPatchesToTree(t, pv.patchList);
                            refreshPreviewDisplay();
                        }
                    } catch (e) {}
                }, 0);
                return ret;
            } catch (err) {
                errLog("[预览回调异常][" + label + "] " + errText(err));
                return undefined;
            }
        };
    }

    function previewNodesForDisplay() {
        var hooks = { wrapUserCallback: wrapUserCallback };
        var budget = { count: 800 };
        var children = [];
        var status = pv.lastTree
            ? ("页面已渲染：" + String(pv.page.title || "未命名") + "（点击/输入已在代理沙箱内拦截错误）")
            : "尚未捕获到 registerPage 界面：请确认勾选了 ui.declare 权限，并调用 ctx.ui.registerPage({...})";
        children.push({ type: "text", text: status, tone: pv.lastTree ? "success" : "muted", size: 12 });
        if (pv.lastTree) {
            var rootNode = sanitizePreviewTree(pv.lastTree, hooks, 0, budget);
            if (rootNode) children.push(rootNode);
        }
        if (pv.dialog && pv.lastDialogTree) {
            var dRoot = sanitizePreviewTree(pv.lastDialogTree, hooks, 0, budget);
            var dc = [{ type: "badge", text: "预览内弹窗 · " + String(pv.dialog.title || "Dialog"), tone: "accent" }];
            if (dRoot) dc.push(dRoot);
            children.push({ type: "card", title: "openDialog 预览（为避免打断工作台操作，直接内嵌显示）", children: dc });
        }
        return children;
    }

    function refreshPreviewDisplay() {
        patchProp("preview-container", { children: previewNodesForDisplay() });
    }

    function makePreviewProxyCtx(gen) {
        function permGate(p, action) {
            if (state.perms[p]) return true;
            var msg = "[权限拒绝] " + p + "：" + action + " 已被预览沙箱拒绝（去「权限面板」勾选或授予对应权限）";
            errLog(msg);
            return false;
        }
        function genericBlocked(scopeName, extra) {
            var target = extra || {};
            return new Proxy(target, {
                get: function (t, prop) {
                    if (typeof prop !== "string" || prop === "then") return undefined;
                    if (prop in t) return t[prop];
                    return function () {
                        var args = Array.prototype.slice.call(arguments);
                        errLog("[预览沙箱] 已拦截 " + scopeName + "." + prop + "(" +
                            args.map(function (a) { return String(a).slice(0, 40); }).join(", ") + ")（不真实执行）");
                        return { ok: false, error: "预览模式已拦截该操作" };
                    };
                }
            });
        }

        var previewUi = {
            registerPage: function (opts) {
                if (!permGate("ui.declare", "ctx.ui.registerPage")) return "";
                opts = opts || {};
                if (typeof opts.render !== "function") {
                    errLog("[预览参数错误] registerPage 需要提供 render 函数");
                    return "";
                }
                pv.page = { title: String(opts.title || "预览页面"), render: opts.render };
                info("[预览 ui] registerPage(id=" + String(opts.id || "main") + ", title=" + pv.page.title + ")");
                return "preview-page";
            },
            openDialog: function (opts) {
                if (!permGate("ui.declare", "ctx.ui.openDialog")) return "";
                opts = opts || {};
                pv.dialog = { title: String(opts.title || "弹窗"), render: opts.render };
                info("[预览 ui] openDialog(" + pv.dialog.title + ")（内嵌显示于预览区）");
                return "preview-dialog";
            },
            closeDialog: function () { pv.dialog = null; pv.lastDialogTree = null; refreshPreviewDisplay(); return true; },
            update: function (handle) {
                try {
                    if (pv.page && typeof pv.page.render === "function") pv.lastTree = pv.page.render();
                    refreshPreviewDisplay();
                    return true;
                } catch (e) { errLog("[预览 update 异常] " + errText(e)); return false; }
            },
            setProps: function (handle, props) { return previewUi.patchNode(handle, "", props); },
            patchNode: function (handle, key, props) {
                if (!props || typeof props !== "object") return false;
                pv.patchList.push({ key: String(key), props: cloneObj(props) });
                if (pv.patchList.length > 120) pv.patchList = pv.patchList.slice(-80);
                var tree = pv.lastTree;
                if (key === "" && tree) {
                    for (var k in props) if (k !== "key" && k !== "type") tree[k] = props[k];
                } else {
                    applyPatchesToTree(tree, [{ key: key, props: props }]);
                }
                refreshPreviewDisplay();
                return true;
            },
            appendLog: function (handle, key, line, maxLines) {
                var k = String(key || "log");
                if (!pv.logBufs[k]) pv.logBufs[k] = [];
                pv.logBufs[k].push(String(line));
                var lim = Number(maxLines) || 500;
                if (pv.logBufs[k].length > lim) pv.logBufs[k] = pv.logBufs[k].slice(-lim);
                info("[预览 appendLog " + k + "] " + String(line));
                var n = findInTreeByKey(pv.lastTree, k);
                if (n) n.lines = pv.logBufs[k].slice();
                refreshPreviewDisplay();
                return true;
            },
            navigate: function (pageId) { info("[预览沙箱] ctx.ui.navigate(\"" + String(pageId) + "\")（预览不切换真实页面）"); return true; },
            notify: function (msg, isErr) { if (isErr) errLog("[预览通知] " + msg); else info("[预览通知] " + msg); }
        };

        var previewFs = {
            pluginDataDir: function () { return "/preview-data"; },
            instanceDir: function () { return { ok: false, error: "预览模式不返回真实实例目录" }; },
            readText: function (p) {
                var path = String(p);
                if (Object.prototype.hasOwnProperty.call(pv.vfs, path))
                    return { ok: true, text: pv.vfs[path] };
                info("[预览沙箱] fs.readText(\"" + path + "\")（仅返回虚拟文件系统内容）");
                return { ok: false, error: "预览虚拟文件系统中不存在：" + path };
            },
            writeText: function (p, c) {
                var path = String(p);
                pv.vfs[path] = String(c);
                info("[预览沙箱] fs.writeText 已写入虚拟内存文件：" + path + "（" + String(c).length + " 字符，未落盘）");
                return { ok: true };
            },
            listDir: function (p) {
                var dir = String(p).replace(/\/+$/, "");
                var files = [];
                for (var k in pv.vfs) if (k.indexOf(dir + "/") === 0) files.push({ name: k.slice(dir.length + 1), path: k, size: pv.vfs[k].length });
                return { ok: true, path: dir, files: files };
            },
            fileExists: function (p) { return Object.prototype.hasOwnProperty.call(pv.vfs, String(p)); },
            makeDir: function (p) { info("[预览沙箱] fs.makeDir(\"" + String(p) + "\")"); return { ok: true }; },
            remove: function (p) { delete pv.vfs[String(p)]; return { ok: true }; },
            copy: function (from, to) {
                if (pv.vfs[String(from)] !== undefined) pv.vfs[String(to)] = pv.vfs[String(from)];
                return { ok: true };
            },
            move: function (from, to) {
                if (pv.vfs[String(from)] !== undefined) { pv.vfs[String(to)] = pv.vfs[String(from)]; delete pv.vfs[String(from)]; }
                return { ok: true };
            },
            stat: function (p) {
                var path = String(p), ex = Object.prototype.hasOwnProperty.call(pv.vfs, path);
                return { ok: true, exists: ex, isFile: ex, isDir: !ex, size: ex ? pv.vfs[path].length : 0, path: path };
            },
            readBase64: function (p) {
                if (!Object.prototype.hasOwnProperty.call(pv.vfs, String(p))) return { ok: false, error: "虚拟文件不存在" };
                return { ok: true, base64: base64FromBytes(utf8Bytes(pv.vfs[String(p)])) };
            },
            writeBase64: function (p, b64) {
                pv.vfs[String(p)] = "[binary:" + String(b64).length + "]";
                return { ok: true };
            },
            writeZip: function (p, entries) {
                var names = [];
                for (var k in (entries || {})) names.push(k);
                info("[预览沙箱] fs.writeZip 已拦截：" + p + "（包含 " + names.join(", ") + "，不真实写磁盘）");
                return { ok: true, path: String(p) };
            },
            zipEntries: function () { return { ok: true, entries: [] }; },
            readZipEntry: function () { return { ok: false, error: "预览模式不读取真实压缩包" }; }
        };

        var previewServer = {
            listen: function (opts) {
                if (!permGate("network.listen", "ctx.server.listen")) return { ok: false, error: "缺少 network.listen 权限（启动本地网站服务）" };
                var port = Number(opts && opts.port) || 18765;
                info("[预览沙箱] ctx.server.listen(port=" + port + ") 已拦截：不真实监听端口");
                return { ok: true, id: String((opts && opts.id) || "preview-server"), host: "127.0.0.1", port: port,
                         url: "http://127.0.0.1:" + port + "/", authRequired: false, listening: true };
            },
            stop: function () { return true; },
            list: function () { return []; },
            onRequest: function () { return true; },
            onWebSocket: function () { return true; },
            clients: function () { return []; }
        };

        var previewInstances = {
            list: function () { return []; },
            accounts: function () { return []; },
            currentAccount: function () { return null; },
            isRunning: function () { return false; },
            mods: function () { return []; }
        };

        var inMemStorage = {
            get: function (k, def) { var v = pv.storage[String(k)]; return v === undefined ? def : v; },
            set: function (k, v) { pv.storage[String(k)] = v; return true; }
        };

        var proxyCtx = {
            pluginId: state.targetId,
            pluginInfo: { id: state.targetId, name: state.pluginName, version: state.pluginVer },
            hasPermission: function (p) { return !!state.perms[String(p)]; },
            ui: previewUi,
            fs: previewFs,
            server: previewServer,
            instances: previewInstances,
            storage: inMemStorage,
            shell: {
                openUrl: function (u) { info("[预览沙箱] 已拦截打开外部链接 shell.openUrl(\"" + String(u) + "\")"); return false; }
            },
            clipboard: {
                readText: function () { return ""; },
                writeText: function (t) { info("[预览沙箱] 已拦截剪贴板写入（" + String(t).length + " 字符）"); return true; }
            },
            logger: {
                debug: function (m) { info("[预览 logger.debug] " + m); },
                info: function (m) { info("[预览 logger.info] " + m); },
                warn: function (m) { info("[预览 logger.warn] " + m); },
                error: function (m) { errLog("[预览 logger.error] " + m); }
            },
            config: inMemStorage,
            effect: function (setup) {
                try {
                    var d = setup();
                    if (typeof d === "function") previewDisposers.push(d);
                    return d;
                } catch (e) { errLog("[预览 effect 异常] " + errText(e)); return undefined; }
            },
            onDispose: function (fn) { if (typeof fn === "function") previewDisposers.push(fn); },
            on: function () { return function () {}; },
            off: function () { return true; },
            emit: function () {},
            get: function () { return undefined; },
            hasPermissionDeniedTest: undefined,
            commands: {
                register: function (id) { info("[预览沙箱] commands.register(" + String(id) + ")"); return function () {}; },
                execute: function () { return null; },
                list: function () { return []; }
            }
        };
        proxyCtx.net = genericBlocked("net");
        proxyCtx.processes = genericBlocked("processes");
        proxyCtx.ai = genericBlocked("ai");
        proxyCtx.secrets = genericBlocked("secrets", {
            get: function () { permGate("secrets.use", "ctx.secrets.get"); return ""; }
        });
        proxyCtx.crash = genericBlocked("crash");
        proxyCtx.dev = genericBlocked("dev", {
            pluginsDir: function () { return "/preview-plugins"; }
        });
        proxyCtx.launch = function () { errLog("[预览沙箱] 已拦截直接启动游戏"); return false; };
        return proxyCtx;
    }

    function scheduleAutoPreview() {
        if (previewTimer) clearTimeout(previewTimer);
        var gen = previewGen;
        previewTimer = setTimeout(function () {
            previewTimer = 0;
            try { runPreview(false); } catch (e) { errLog("[预览调度异常] " + errText(e)); }
        }, 700);
    }

    // ---------- 签名密钥管理（本地开发自签，密钥存于工作台私有目录）----------
    function loadOrCreateSigningKey() {
        var keyPath = ctx.fs.pluginDataDir() + "/local-signing-key.json";
        var r = ctx.fs.readText(keyPath);
        if (r && r.ok) {
            try {
                var obj = JSON.parse(String(r.text));
                if (obj && obj.seedHex && String(obj.seedHex).length === 64) {
                    var seedArr = hexToBytes(String(obj.seedHex));
                    var kp = ed25519KeyFromSeed(seedArr);
                    return kp;
                }
            } catch (e) { errLog("读取本地签名密钥失败，将重新生成：" + errText(e)); }
        }
        var seed = [];
        for (var i = 0; i < 16; ++i) {
            seed.push((Math.floor(Math.random() * 256) ^ Math.floor((Date.now() >>> (i % 16)) & 255)) & 255);
        }
        var extra = sha256Bytes(utf8Bytes(String(Date.now()) + ":" + String(Math.random()) + ":" + String(ctx.pluginId)));
        for (var j = 0; j < 16; ++j) seed.push(extra[j]);
        var newKp = ed25519KeyFromSeed(seed.slice(0, 32));
        ctx.fs.writeText(keyPath, JSON.stringify({ seedHex: bytesToHex(newKp.seed), publicKey: newKp.publicHex }, null, 2));
        return newKp;
    }

    // ---------- 打包 + Ed25519 自签 + 本地 HTTP 源 + 市场闭环 ----------
    function startLocalServer(distDir, port) {
        // 已在监听同 id 服务时先关闭再按最新 staticDir / 端口启动
        try { ctx.server.stop(serverId); } catch (e) {}
        var p = Math.max(0, Math.min(65535, Number(port) || 0));
        var res = ctx.server.listen({
            id: serverId, port: p, host: "127.0.0.1", staticDir: distDir,
            auth: false, cors: true, spaFallback: false
        });
        if (!res || !res.ok) {
            errLog("本地源 HTTP 服务启动失败（端口 " + p + "）：" + ((res && res.error) || "未知错误"));
            return null;
        }
        localServerInfo = res;
        state.serverPort = Number(res.port);
        patchProp("port-number", { value: state.serverPort });
        okLog("本地插件源 HTTP 服务已启动：" + res.url + "（根目录 " + distDir + "，免 token）");
        return res;
    }

    function buildAndSignPackage() {
        try {
            var id = String(state.targetId).trim();
            if (!validPluginId(id)) { errLog("打包失败：插件 id 不合法：" + id); return; }
            if (!validSemver(state.pluginVer)) { errLog("打包失败：版本号需形如 1.0.0"); return; }

            var manifest = manifestDraft();
            manifest.minAppVersion = "1.0.0";
            var distDir = ctx.fs.pluginDataDir() + "/dist";
            ctx.fs.makeDir(distDir);

            // 先确保本地 HTTP 服务运行，拿到真实端口后写入 downloadUrl
            var srv = startLocalServer(distDir, state.serverPort);
            if (!srv || !srv.ok) {
                srv = startLocalServer(distDir, 0); // 端口被占用时退回随机端口
                if (!srv) return;
            }

            var packName = id + "-" + manifest.version + ".itslpack";
            var packPath = distDir + "/" + packName;
            var entries = {
                "plugin.json": JSON.stringify(manifest, null, 2) + "\n",
                "main.js": String(state.code)
            };
            var wz = ctx.fs.writeZip(packPath, entries);
            if (!wz || !wz.ok) { errLog("writeZip 打包失败：" + ((wz && wz.error) || "")); return; }
            info("writeZip 已生成：" + wz.path);

            // 读取 zip 原始字节 -> SHA-256 + Ed25519 detached 签名（纯 JS）
            var rb = ctx.fs.readBase64(packPath);
            if (!rb || !rb.ok) { errLog("读取打包产物失败：" + ((rb && rb.error) || "")); return; }
            var rawBytes = bytesFromBase64(String(rb.base64));
            var shaHex = bytesToHex(sha256Bytes(rawBytes));
            var kp = loadOrCreateSigningKey();
            var sigB64 = base64FromBytes(ed25519SignBytes(rawBytes, kp));
            lastPackPath = packPath;
            lastPackSig = sigB64;
            lastPackSha = shaHex;
            lastPubHex = kp.publicHex;

            var sourceBaseUrl = String(srv.url);
            if (sourceBaseUrl.slice(-1) !== "/") sourceBaseUrl += "/";
            var pluginsJson = {
                version: 1,
                publicKey: kp.publicHex,
                plugins: [{
                    id: manifest.id,
                    name: manifest.name,
                    version: manifest.version,
                    author: manifest.author,
                    description: manifest.description,
                    subtitle: manifest.subtitle,
                    icon: manifest.icon,
                    minAppVersion: manifest.minAppVersion,
                    permissions: manifest.permissions,
                    category: "dev",
                    tags: ["工作台生成", "自签"],
                    downloadUrl: sourceBaseUrl + packName,
                    sha256: shaHex,
                    signature: sigB64,
                    size: rawBytes.length
                }]
            };
            var pjRes = ctx.fs.writeText(distDir + "/plugins.json", JSON.stringify(pluginsJson, null, 2) + "\n");
            if (!pjRes || !pjRes.ok) { errLog("写入 plugins.json 失败：" + ((pjRes && pjRes.error) || "")); return; }
            okLog("自签完成：SHA-256 " + shaHex.slice(0, 16) + "…，Ed25519 签名已写入 plugins.json（公钥 " + kp.publicHex.slice(0, 16) + "…）");

            // 注册到插件市场（addSource / 已存在则启用并 refresh）
            var regUrl = sourceBaseUrl + "plugins.json";
            var reg = ctx.dev.registerMarketSource("工作台本地源", regUrl, kp.publicHex);
            if (reg && reg.ok) {
                lastSourceUrl = regUrl;
                saveSettings();
                okLog("已注册并刷新插件市场源：" + regUrl + (reg.existed ? "（复用已有源）" : ""));
            } else {
                errLog("注册插件市场源失败：" + ((reg && reg.error) || "未知错误") + "；可手动在市场添加 " + regUrl);
            }
            updatePackStatusUi("打包自签成功 · 已启动本地源并注册市场（点击「从市场一键安装」走签名校验安装流程）");
            ctx.ui.update(pageHandle);
        } catch (err) {
            errLog("[打包异常] " + errText(err));
        }
    }

    function updatePackStatusUi(msg) {
        patchProp("pack-status", { text: msg });
        patchProp("source-url-text", { text: lastSourceUrl || "尚未启动本地源" });
        patchProp("pubkey-text", { text: lastPubHex ? ("源公钥 hex：" + lastPubHex) : "" });
        patchProp("pack-path-text", { text: lastPackPath ? ("产物：" + lastPackPath) : "" });
    }

    function installFromMarketFlow() {
        if (!lastSourceUrl || !lastPackPath) {
            errLog("请先点击「打包并自签」生成本地源与签名包，再执行从市场安装");
            return;
        }
        var res = ctx.dev.installFromMarket(String(state.targetId).trim());
        if (res && res.ok) {
            okLog("已请求市场安装「" + state.targetId + "」：宿主正在从本地源下载 .itslpack 并校验 sha256 与 Ed25519 签名，稍后请在弹出的安装预览窗确认授权");
        } else {
            errLog("市场安装触发失败：" + ((res && res.error) || "") + "（若市场尚未刷新完成，请 1 秒后重试）");
        }
    }

    // ---------- 页面树构建 ----------
    function buildTemplateTab() {
        return { type: "column", spacing: 12, children: [
            { type: "card", title: "1. 一键生成插件模板", spacing: 12, children: [
                { type: "text", text: "填写基础信息后生成符合 PluginPackage 规范的 plugin.json 与 main.js 骨架，写入 plugins/<id>/ 目录、授予所选权限并自动启动，同时在预览页渲染效果。", tone: "muted", size: 12 },
                { type: "input", key: "tpl-id-input", value: state.targetId, live: true, placeholder: "插件 id（如 my-tools）", onChange: function (v) {
                    state.targetId = String(v || "").trim(); saveSettings();
                } },
                { type: "input", value: state.pluginName, live: true, placeholder: "插件中文名称", onChange: function (v) {
                    state.pluginName = String(v || ""); saveSettings();
                } },
                { type: "input", value: state.pluginDesc, live: true, placeholder: "一句话描述插件功能", onChange: function (v) {
                    state.pluginDesc = String(v || ""); saveSettings();
                } },
                { type: "input", value: state.pluginVer, live: true, placeholder: "版本号（如 1.0.0）", onChange: function (v) {
                    state.pluginVer = String(v || "").trim(); saveSettings();
                } },
                { type: "row", spacing: 10, children: [
                    { type: "button", text: "生成模板并写入插件目录", variant: "primary", onClick: function () {
                        var opts = { id: state.targetId, name: state.pluginName, version: state.pluginVer, description: state.pluginDesc };
                        if (!validPluginId(opts.id)) { errLog("生成失败：id 需匹配 ^[a-z0-9][a-z0-9_-]{1,63}$"); return; }
                        if (!validSemver(opts.version)) { errLog("生成失败：版本号需形如 1.0.0"); return; }
                        var m = manifestDraft();
                        var code = buildTemplateCode({ name: opts.name, description: opts.description, permissions: m.permissions });
                        state.code = code;
                        var wr = writePluginFiles(code, m);
                        if (!wr.ok) { errLog("模板写入失败：" + wr.error); return; }
                        okLog("模板已生成并写入 " + wr.dir + "（plugin.json + main.js）");
                        applyPermsToTarget();
                        runPreview(true);
                        patchProp("code-editor", { value: state.code });
                        patchProp("tpl-status", { text: "已生成并热启动：" + wr.dir });
                    } },
                    { type: "button", text: "打开插件目录", onClick: function () {
                        ctx.dev.openPluginsFolder();
                    } },
                    { type: "button", text: "用模板覆盖编辑器（仅内存）", variant: "ghost", onClick: function () {
                        state.code = buildTemplateCode({ name: state.pluginName, description: state.pluginDesc, permissions: selectedPerms() });
                        patchProp("code-editor", { value: state.code });
                        info("已在编辑器缓冲中重置为最新模板（尚未写入磁盘）");
                    } }
                ] },
                { type: "text", key: "tpl-status", text: "提示：生成后目标插件会出现在左侧「插件」导航分组中，可切换至「代码编辑与热重载」修改逻辑。", tone: "muted", size: 12 }
            ] }
        ] };
    }

    function buildEditorTab() {
        return { type: "column", spacing: 12, children: [
            { type: "card", title: "2. 内嵌代码编辑器 + 保存热重载", spacing: 10, children: [
                { type: "row", spacing: 10, children: [
                    { type: "text", text: "目标插件 id：" + state.targetId, key: "editor-target-label", bold: true },
                    { type: "button", text: "保存并热重载", variant: "primary", compact: true, onClick: function () {
                        var m = manifestDraft();
                        var wr = writePluginFiles(state.code, m);
                        if (!wr.ok) { errLog("保存失败：" + wr.error); return; }
                        okLog("已保存 main.js / plugin.json 至 " + wr.dir);
                        applyPermsToTarget();
                        runPreview(true);
                        patchProp("editor-status", { text: "已保存并触发热重载：" + new Date().toLocaleTimeString() });
                    } },
                    { type: "button", text: "从目录重新载入", compact: true, onClick: function () {
                        var dir = ctx.dev.pluginsDir() + "/" + state.targetId;
                        var r1 = ctx.fs.readText(dir + "/plugin.json");
                        var r2 = ctx.fs.readText(dir + "/main.js");
                        if (!r1 || !r1.ok || !r2 || !r2.ok) { errLog("载入失败：目标目录中尚无 plugin.json 或 main.js，请先生成模板"); return; }
                        try {
                            var m = JSON.parse(String(r1.text));
                            state.targetId = String(m.id || state.targetId);
                            state.pluginName = String(m.name || state.pluginName);
                            state.pluginDesc = String(m.description || state.pluginDesc);
                            state.pluginVer = String(m.version || state.pluginVer);
                            state.perms = permMapFromList(m.permissions || []);
                            state.code = String(r2.text || "");
                            saveSettings();
                            patchProp("code-editor", { value: state.code });
                            patchProp("perm-summary", { text: riskSummaryText() });
                            patchProp("perm-list", { children: permRows() });
                            runPreview(true);
                            okLog("已从 " + dir + " 重新载入源码与权限声明");
                        } catch (e) { errLog("解析 plugin.json 失败：" + errText(e)); }
                    } },
                    { type: "button", text: "仅运行预览", compact: true, onClick: function () { runPreview(true); } }
                ] },
                { type: "textarea", key: "code-editor", value: state.code, live: true, height: 440,
                  placeholder: "在此编写 main.js（导出 function apply(ctx)）…",
                  onChange: function (val) {
                      state.code = String(val || "");
                      patchProp("editor-status", { text: "编辑中（已更新内存缓冲，700ms 后自动刷新预览；点击「保存并热重载」写入插件目录）" });
                      scheduleAutoPreview();
                  } },
                { type: "text", key: "editor-status", text: "编辑器已就绪（textarea live 逐字同步；输入代码只刷新预览，不自动写盘以免半成品触发宿主熔断）", tone: "muted", size: 12 }
            ] }
        ] };
    }

    function buildPermTab() {
        return { type: "column", spacing: 12, children: [
            { type: "card", title: "3. 权限勾选面板（与 PluginPackage 20 项权限目录一致）", spacing: 10, children: [
                { type: "text", key: "perm-summary", text: riskSummaryText(), bold: true, size: 13 },
                { type: "row", spacing: 8, children: [
                    { type: "button", text: "全选", compact: true, onClick: function () {
                        for (var i = 0; i < PERMISSION_CATALOG.length; ++i) state.perms[PERMISSION_CATALOG[i].id] = true;
                        saveSettings(); patchProp("perm-list", { children: permRows() }); patchProp("perm-summary", { text: riskSummaryText() });
                    } },
                    { type: "button", text: "清空", compact: true, onClick: function () {
                        state.perms = {}; saveSettings(); patchProp("perm-list", { children: permRows() }); patchProp("perm-summary", { text: riskSummaryText() });
                    } },
                    { type: "button", text: "推荐开发预设", compact: true, onClick: function () {
                        state.perms = permMapFromList(["ui.declare", "instances.read", "shell.openUrl"]);
                        saveSettings(); patchProp("perm-list", { children: permRows() }); patchProp("perm-summary", { text: riskSummaryText() });
                    } },
                    { type: "button", text: "应用权限到目标并热重载", variant: "primary", compact: true, onClick: function () { applyPermsToTarget(); } }
                ] },
                { type: "text", text: "勾选写入工作台状态；点「应用权限」或「保存并热重载」时通过 ctx.dev.syncPermissions 同步 grantedPermissions 并重启目标插件（不会越权授予 plugin.json 未声明的权限）。", tone: "muted", size: 12 },
                { type: "column", key: "perm-list", spacing: 8, children: permRows() }
            ] }
        ] };
    }

    function buildPreviewTab() {
        return { type: "column", spacing: 12, children: [
            { type: "card", title: "4. 实时预览 + 报错日志（代理 ctx 沙箱）", spacing: 10, children: [
                { type: "row", spacing: 8, children: [
                    { type: "button", text: "立即运行预览", variant: "primary", compact: true, onClick: function () { runPreview(true); } },
                    { type: "button", text: "清空日志", compact: true, onClick: function () {
                        logLines = [];
                        patchProp("log-container", { children: [ buildLogViewNode() ] });
                        info("日志已清空");
                    } }
                ] },
                { type: "text", text: "沙箱说明：预览中的 ctx 由工作台代理——registerPage 捕获组件树就地渲染；网络/进程/文件/弹窗/外链默认拦截或虚拟化并记录日志；勾选权限不足时输出权限拒绝日志。", tone: "muted", size: 12 },
                { type: "column", key: "preview-container", spacing: 10, children: previewNodesForDisplay() }
            ] },
            { type: "card", title: "运行 / 异常 / 权限拒绝日志", key: "log-card", children: [
                { type: "column", key: "log-container", children: [ buildLogViewNode() ] }
            ] }
        ] };
    }

    function buildLogViewNode() {
        return { type: "logView", key: "workbench-log", lines: logLines.slice(-500), height: 230, maxLines: 1000 };
    }

    function buildPackTab() {
        return { type: "column", spacing: 12, children: [
            { type: "card", title: "5. 一键打包 + 自签本地源 + 市场安装闭环", spacing: 10, children: [
                { type: "text", text: "使用 ctx.fs.writeZip 生成 .itslpack；纯 JS Ed25519 对 zip 原始字节做 detached 签名，生成带 sha256 / signature / downloadUrl 的 plugins.json；通过 ctx.server.listen 在 127.0.0.1 提供免 token 静态源并自动注册进插件市场。", tone: "muted", size: 12 },
                { type: "row", spacing: 10, children: [
                    { type: "text", text: "本地源端口：" },
                    { type: "number", key: "port-number", value: state.serverPort, min: 0, max: 65535, step: 1, onChange: function (v) {
                        state.serverPort = Number(v) || 0; saveSettings();
                    } },
                    { type: "text", text: "（0 表示自动分配；若默认端口被占用会自动回退随机端口）", tone: "muted", size: 12 }
                ] },
                { type: "row", spacing: 10, children: [
                    { type: "button", text: "一键打包 + 自签 + 启动本地源", variant: "primary", onClick: buildAndSignPackage },
                    { type: "button", text: "从市场一键安装", onClick: installFromMarketFlow },
                    { type: "button", text: "直接安装本地包（免市场）", onClick: function () {
                        if (!lastPackPath) { errLog("请先生成并打包 .itslpack"); return; }
                        var r = ctx.dev.installPackage(lastPackPath, selectedPerms());
                        if (r && r.ok) okLog("本地包已直接安装并热启动：" + lastPackPath);
                        else errLog("本地包安装失败：" + ((r && r.error) || ""));
                    } }
                ] },
                { type: "text", key: "pack-status", text: lastPackPath ? ("上次产物：" + lastPackPath) : "尚未打包。点击左侧按钮一键完成打包、自签、本地源启动与市场源注册。", bold: true, size: 12 },
                { type: "text", key: "source-url-text", text: lastSourceUrl ? ("源地址：" + lastSourceUrl) : "本地源地址：尚未启动", tone: "accent", size: 12 },
                { type: "text", key: "pubkey-text", text: lastPubHex ? ("源公钥 hex：" + lastPubHex) : "", tone: "muted", size: 12, wrap: true },
                { type: "text", text: "闭环验证：安装时会显示第三方源签名（sourceVerified）校验状态；若从市场入口进入，可在「插件市场」页查看到「工作台本地源」。", tone: "muted", size: 12 }
            ] }
        ] };
    }

    function buildPageTree() {
        return {
            type: "column",
            spacing: 12,
            children: [
                {
                    type: "card",
                    spacing: 6,
                    children: [
                        { type: "row", spacing: 10, children: [
                            { type: "text", text: "插件开发工作台", size: 18, bold: true },
                            { type: "badge", text: "Plugin Dev Workbench", tone: "accent" }
                        ] },
                        { type: "text", text: "模板生成 · 代码编辑与热重载 · 20 项权限面板 · 代理沙箱实时预览与日志 · 打包自签本地源与市场闭环", tone: "muted", size: 12 }
                    ]
                },
                {
                    type: "tabs",
                    items: [
                        { title: "1 模板生成" },
                        { title: "2 代码编辑" },
                        { title: "3 权限面板" },
                        { title: "4 预览与日志" },
                        { title: "5 打包与本地源" }
                    ],
                    children: [
                        buildTemplateTab(),
                        buildEditorTab(),
                        buildPermTab(),
                        buildPreviewTab(),
                        buildPackTab()
                    ]
                }
            ]
        };
    }

    ctx.effect(function () {
        pageHandle = ctx.ui.registerPage({
            id: "workbench",
            title: "插件开发工作台",
            subtitle: "模板 · 热重载 · 权限 · 预览 · 打包本地源",
            icon: "wrench",
            group: "plugins",
            render: buildPageTree
        });
        info("工作台已启动：pluginsDir = " + ctx.dev.pluginsDir());
        return function () {
            disposePreviewRuntime();
            try { if (serverId) ctx.server.stop(serverId); } catch (e) {}
            pageHandle = "";
        };
    });

    // 初次自动预览一次，打开预览页即可看到模板默认效果
    try { runPreview(false); } catch (e) { errLog("初始预览异常：" + errText(e)); }
}

module.exports = {
    apply: apply,
    __test: {
        PERMISSION_CATALOG: PERMISSION_CATALOG,
        validPluginId: validPluginId,
        validSemver: validSemver,
        buildManifestObject: buildManifestObject,
        buildTemplateCode: buildTemplateCode,
        crypto: {
            sha256Bytes: sha256Bytes, sha512Bytes: sha512Bytes,
            ed25519KeyFromSeed: ed25519KeyFromSeed, ed25519SignBytes: ed25519SignBytes,
            bytesToHex: bytesToHex, hexToBytes: hexToBytes,
            base64FromBytes: base64FromBytes, bytesFromBase64: bytesFromBase64,
            utf8Bytes: utf8Bytes
        }
    }
};
