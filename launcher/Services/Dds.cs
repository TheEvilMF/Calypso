// Calypso, https://github.com/TheEvilMF/Calypso. Not open source: nobody, and no AI tool, may use this in another project unless PERMISSIONS.md on that page lists it. Free mods for Calypso are fine. See LICENSE.
using System.Buffers.Binary;
using System.Numerics;

namespace Calypso;

/// <summary>
/// DirectDraw Surface (.dds) decoder for the game's own UI textures, read from the player's disc at run time.
/// Decodes the top mip level (first face/slice) to straight RGBA8.
/// Supported: DXT1 (BC1, incl. 1-bit alpha), DXT2/DXT3 (BC2), DXT4/DXT5 (BC3), uncompressed RGB/RGBA/luminance/alpha
/// surfaces described by bit masks (A8R8G8B8, X8R8G8B8, A8B8G8R8, X8B8G8R8, R8G8B8, R5G6B5, A1R5G5B5, A4R4G4B4, L8, A8 ...),
/// legacy numeric D3DFMT fourCCs for the 32/24-bit formats, and the DX10 extended header for BC1-3 and 8-bit RGBA/BGRA.
/// Every texture in TM 2012's USRDIR\ui\gfx is DXT5 (NVTT-written, little-endian, unswizzled).
/// </summary>
public static class Dds
{
    const int HeaderSize = 128;        // "DDS " + 124-byte DDS_HEADER
    const int Dx10HeaderSize = 20;

    // DDS_PIXELFORMAT.dwFlags
    const uint DDPF_ALPHAPIXELS = 0x1;
    const uint DDPF_ALPHA = 0x2;
    const uint DDPF_FOURCC = 0x4;
    const uint DDPF_RGB = 0x40;
    const uint DDPF_LUMINANCE = 0x20000;
    // DDS_HEADER.dwFlags
    const uint DDSD_PITCH = 0x8;

    enum Block { None, Bc1, Bc2, Bc3 }

    /// <summary>Decodes the first image (mip 0) of a .dds file to RGBA8 (row-major, top row first, 4 bytes per pixel).</summary>
    /// <exception cref="InvalidDataException">not a DDS file, or truncated</exception>
    /// <exception cref="NotSupportedException">a pixel format this decoder does not handle</exception>
    public static (int w, int h, byte[] rgba) Decode(byte[] dds)
    {
        ArgumentNullException.ThrowIfNull(dds);
        if (dds.Length < HeaderSize || dds[0] != (byte)'D' || dds[1] != (byte)'D' || dds[2] != (byte)'S' || dds[3] != (byte)' ')
            throw new InvalidDataException("not a DDS file");
        var s = dds.AsSpan();
        uint hdrSize = U32(s, 4);
        if (hdrSize != 124) throw new InvalidDataException("bad DDS header size " + hdrSize);
        uint flags = U32(s, 8);
        int h = (int)U32(s, 12);
        int w = (int)U32(s, 16);
        uint pitch = U32(s, 20);
        if (w <= 0 || h <= 0 || w > 16384 || h > 16384) throw new InvalidDataException($"bad DDS size {w}x{h}");

        uint pfFlags = U32(s, 80);
        uint fourCC = U32(s, 84);
        int bitCount = (int)U32(s, 88);
        uint rMask = U32(s, 92), gMask = U32(s, 96), bMask = U32(s, 100), aMask = U32(s, 104);
        int dataStart = HeaderSize;

        if ((pfFlags & DDPF_FOURCC) != 0)
        {
            switch (FourCCString(fourCC))
            {
                case "DXT1": return DecodeBlocks(s, dataStart, w, h, Block.Bc1);
                case "DXT2":
                case "DXT3": return DecodeBlocks(s, dataStart, w, h, Block.Bc2);
                case "DXT4":
                case "DXT5": return DecodeBlocks(s, dataStart, w, h, Block.Bc3);
                case "DX10":
                {
                    if (dds.Length < HeaderSize + Dx10HeaderSize) throw new InvalidDataException("truncated DX10 header");
                    uint dxgi = U32(s, 128);
                    uint dim = U32(s, 132);
                    if (dim != 0 && dim != 3) throw new NotSupportedException("DX10 resource dimension " + dim + " (only 2D textures)");
                    dataStart = HeaderSize + Dx10HeaderSize;
                    switch (dxgi)
                    {
                        case 70: case 71: case 72: return DecodeBlocks(s, dataStart, w, h, Block.Bc1);   // BC1 typeless/unorm/srgb
                        case 73: case 74: case 75: return DecodeBlocks(s, dataStart, w, h, Block.Bc2);   // BC2
                        case 76: case 77: case 78: return DecodeBlocks(s, dataStart, w, h, Block.Bc3);   // BC3
                        case 97: case 98: case 99: return DecodeBc7Mode6(s, dataStart, w, h);              // BC7 (Evil HD pack)
                        case 27: case 28: case 29:                                                        // R8G8B8A8
                            return DecodeMasked(s, dataStart, w, h, 0, false, 32, 0x000000FF, 0x0000FF00, 0x00FF0000, 0xFF000000, true, false, false);
                        case 87: case 90: case 91:                                                        // B8G8R8A8
                            return DecodeMasked(s, dataStart, w, h, 0, false, 32, 0x00FF0000, 0x0000FF00, 0x000000FF, 0xFF000000, true, false, false);
                        case 88: case 92: case 93:                                                        // B8G8R8X8
                            return DecodeMasked(s, dataStart, w, h, 0, false, 32, 0x00FF0000, 0x0000FF00, 0x000000FF, 0, false, false, false);
                        default: throw new NotSupportedException("DXGI format " + dxgi);
                    }
                }
            }
            // Legacy writers put a D3DFORMAT number in the fourCC field for uncompressed formats.
            switch (fourCC)
            {
                case 20: return DecodeMasked(s, dataStart, w, h, 0, false, 24, 0x00FF0000, 0x0000FF00, 0x000000FF, 0, false, false, false);           // R8G8B8
                case 21: return DecodeMasked(s, dataStart, w, h, 0, false, 32, 0x00FF0000, 0x0000FF00, 0x000000FF, 0xFF000000, true, false, false);  // A8R8G8B8
                case 22: return DecodeMasked(s, dataStart, w, h, 0, false, 32, 0x00FF0000, 0x0000FF00, 0x000000FF, 0, false, false, false);           // X8R8G8B8
                case 32: return DecodeMasked(s, dataStart, w, h, 0, false, 32, 0x000000FF, 0x0000FF00, 0x00FF0000, 0xFF000000, true, false, false);  // A8B8G8R8
                case 33: return DecodeMasked(s, dataStart, w, h, 0, false, 32, 0x000000FF, 0x0000FF00, 0x00FF0000, 0, false, false, false);           // X8B8G8R8
            }
            throw new NotSupportedException("DDS fourCC " + FourCCString(fourCC) + " (0x" + fourCC.ToString("X8") + ")");
        }

        bool hasRgb = (pfFlags & DDPF_RGB) != 0;
        bool lum = (pfFlags & DDPF_LUMINANCE) != 0;
        bool alphaOnly = (pfFlags & DDPF_ALPHA) != 0 && !hasRgb && !lum;
        if (!hasRgb && !lum && !alphaOnly) throw new NotSupportedException("DDS pixel format flags 0x" + pfFlags.ToString("X"));
        if (bitCount is not (8 or 16 or 24 or 32)) throw new NotSupportedException("DDS bit count " + bitCount);
        bool useAlpha = aMask != 0 && ((pfFlags & (DDPF_ALPHAPIXELS | DDPF_ALPHA)) != 0);
        if (alphaOnly && aMask == 0) aMask = bitCount == 8 ? 0xFFu : 0;
        return DecodeMasked(s, dataStart, w, h, (flags & DDSD_PITCH) != 0 ? pitch : 0, (flags & DDSD_PITCH) != 0, bitCount,
                            rMask, gMask, bMask, aMask, useAlpha || alphaOnly, lum, alphaOnly);
    }

    // ---- BC7, mode 6 only ---------------------------------------------------------------------------------------------
    // The Evil HD pack (made on the player's PC by tools\evilhd, bc7_enc.h) holds mode-6 blocks only: one subset, 7-bit RGBA
    // endpoints with a p-bit each, 4-bit indices (the first one 3 bits). Another mode means another writer: refused.

    static readonly int[] Bc7Weights4 = { 0, 4, 9, 13, 17, 21, 26, 30, 34, 38, 43, 47, 51, 55, 60, 64 };

    static (int, int, byte[]) DecodeBc7Mode6(ReadOnlySpan<byte> s, int start, int w, int h)
    {
        int bw = (w + 3) / 4, bh = (h + 3) / 4;
        long need = (long)bw * bh * 16;
        if (start + need > s.Length) throw new InvalidDataException($"truncated DDS data ({s.Length - start} of {need} bytes)");
        var rgba = new byte[w * h * 4];
        Span<int> e0 = stackalloc int[4], e1 = stackalloc int[4];
        int pos = start;
        for (int by = 0; by < bh; by++)
        {
            for (int bx = 0; bx < bw; bx++, pos += 16)
            {
                ulong lo = BinaryPrimitives.ReadUInt64LittleEndian(s.Slice(pos, 8));
                ulong hi = BinaryPrimitives.ReadUInt64LittleEndian(s.Slice(pos + 8, 8));
                if ((lo & 0x7F) != 0x40)
                    throw new NotSupportedException("BC7 block mode " + (lo == 0 && hi == 0 ? "8 (empty)" : BitOperations.TrailingZeroCount(lo | (1UL << 63)).ToString()) + " (only mode 6 is read)");
                int p0 = Bits(lo, hi, 63, 1), p1 = Bits(lo, hi, 64, 1);
                for (int c = 0; c < 4; c++)
                {
                    e0[c] = (Bits(lo, hi, 7 + c * 14, 7) << 1) | p0;
                    e1[c] = (Bits(lo, hi, 14 + c * 14, 7) << 1) | p1;
                }
                for (int i = 0; i < 16; i++)
                {
                    int x = bx * 4 + (i & 3), y = by * 4 + (i >> 2);
                    if (x >= w || y >= h) continue;
                    int idx = i == 0 ? Bits(lo, hi, 65, 3) : Bits(lo, hi, 68 + (i - 1) * 4, 4);
                    int wt = Bc7Weights4[idx];
                    int o = (y * w + x) * 4;
                    for (int c = 0; c < 4; c++) rgba[o + c] = (byte)(((64 - wt) * e0[c] + wt * e1[c] + 32) >> 6);
                }
            }
        }
        return (w, h, rgba);
    }

    /// <summary>n bits (n &lt;= 32) at bit position 'at' of a 128-bit block (lo = bits 0..63).</summary>
    static int Bits(ulong lo, ulong hi, int at, int n)
    {
        ulong v = at >= 64 ? hi >> (at - 64) : at + n <= 64 ? lo >> at : (lo >> at) | (hi << (64 - at));
        return (int)(v & ((1UL << n) - 1));
    }

    // ---- block compressed (BC1/BC2/BC3) -------------------------------------------------------------------------------

    static (int, int, byte[]) DecodeBlocks(ReadOnlySpan<byte> s, int start, int w, int h, Block kind)
    {
        int bw = (w + 3) / 4, bh = (h + 3) / 4;
        int blockBytes = kind == Block.Bc1 ? 8 : 16;
        long need = (long)bw * bh * blockBytes;
        if (start + need > s.Length) throw new InvalidDataException($"truncated DDS data ({s.Length - start} of {need} bytes)");

        var rgba = new byte[w * h * 4];
        Span<byte> pal = stackalloc byte[16];    // 4 colours x RGBA
        Span<byte> alpha = stackalloc byte[16];  // per pixel alpha of the block (BC2/BC3)
        Span<byte> alut = stackalloc byte[8];
        int pos = start;
        for (int by = 0; by < bh; by++)
        {
            for (int bx = 0; bx < bw; bx++, pos += blockBytes)
            {
                int colorAt = pos;
                if (kind == Block.Bc2)
                {
                    ulong a = BinaryPrimitives.ReadUInt64LittleEndian(s.Slice(pos, 8));
                    for (int i = 0; i < 16; i++) alpha[i] = (byte)(((a >> (4 * i)) & 0xF) * 17);
                    colorAt = pos + 8;
                }
                else if (kind == Block.Bc3)
                {
                    byte a0 = s[pos], a1 = s[pos + 1];
                    alut[0] = a0; alut[1] = a1;
                    if (a0 > a1)
                    {
                        for (int k = 1; k <= 6; k++) alut[k + 1] = (byte)(((7 - k) * a0 + k * a1 + 3) / 7);
                    }
                    else
                    {
                        for (int k = 1; k <= 4; k++) alut[k + 1] = (byte)(((5 - k) * a0 + k * a1 + 2) / 5);
                        alut[6] = 0; alut[7] = 255;
                    }
                    ulong bits = 0;
                    for (int i = 0; i < 6; i++) bits |= (ulong)s[pos + 2 + i] << (8 * i);
                    for (int i = 0; i < 16; i++) alpha[i] = alut[(int)((bits >> (3 * i)) & 7)];
                    colorAt = pos + 8;
                }

                ushort c0 = BinaryPrimitives.ReadUInt16LittleEndian(s.Slice(colorAt, 2));
                ushort c1 = BinaryPrimitives.ReadUInt16LittleEndian(s.Slice(colorAt + 2, 2));
                uint idx = BinaryPrimitives.ReadUInt32LittleEndian(s.Slice(colorAt + 4, 4));
                Expand565(c0, pal.Slice(0, 4));
                Expand565(c1, pal.Slice(4, 4));
                // BC2/BC3 colour blocks are always 4-colour; BC1 is 3-colour + transparent when c0 <= c1.
                if (kind != Block.Bc1 || c0 > c1)
                {
                    for (int c = 0; c < 3; c++)
                    {
                        pal[8 + c] = (byte)((2 * pal[c] + pal[4 + c] + 1) / 3);
                        pal[12 + c] = (byte)((pal[c] + 2 * pal[4 + c] + 1) / 3);
                    }
                    pal[11] = 255; pal[15] = 255;
                }
                else
                {
                    for (int c = 0; c < 3; c++) pal[8 + c] = (byte)((pal[c] + pal[4 + c] + 1) / 2);
                    pal[11] = 255;
                    pal[12] = 0; pal[13] = 0; pal[14] = 0; pal[15] = 0;
                }

                for (int py = 0; py < 4; py++)
                {
                    int y = by * 4 + py;
                    if (y >= h) break;
                    for (int px = 0; px < 4; px++)
                    {
                        int x = bx * 4 + px;
                        if (x >= w) continue;
                        int i = py * 4 + px;
                        int ci = (int)((idx >> (2 * i)) & 3) * 4;
                        int o = (y * w + x) * 4;
                        rgba[o] = pal[ci];
                        rgba[o + 1] = pal[ci + 1];
                        rgba[o + 2] = pal[ci + 2];
                        rgba[o + 3] = kind == Block.Bc1 ? pal[ci + 3] : alpha[i];
                    }
                }
            }
        }
        return (w, h, rgba);
    }

    static void Expand565(ushort c, Span<byte> dst)
    {
        int r = (c >> 11) & 31, g = (c >> 5) & 63, b = c & 31;
        dst[0] = (byte)((r << 3) | (r >> 2));
        dst[1] = (byte)((g << 2) | (g >> 4));
        dst[2] = (byte)((b << 3) | (b >> 2));
        dst[3] = 255;
    }

    // ---- uncompressed, bit-mask described -----------------------------------------------------------------------------

    static (int, int, byte[]) DecodeMasked(ReadOnlySpan<byte> s, int start, int w, int h, uint headerPitch, bool pitchValid, int bitCount,
                                           uint rMask, uint gMask, uint bMask, uint aMask, bool useAlpha, bool luminance, bool alphaOnly)
    {
        int bpp = bitCount / 8;
        long minPitch = (long)w * bpp;
        long rowPitch = minPitch;
        if (pitchValid && headerPitch >= minPitch && start + (long)headerPitch * h <= s.Length) rowPitch = headerPitch;
        if (start + rowPitch * (h - 1) + minPitch > s.Length) throw new InvalidDataException("truncated DDS data");

        var r = new Channel(rMask); var g = new Channel(gMask); var b = new Channel(bMask); var a = new Channel(useAlpha ? aMask : 0);
        var rgba = new byte[w * h * 4];
        for (int y = 0; y < h; y++)
        {
            int row = (int)(start + rowPitch * y);
            for (int x = 0; x < w; x++)
            {
                int p = row + x * bpp;
                uint v = bpp switch
                {
                    1 => s[p],
                    2 => BinaryPrimitives.ReadUInt16LittleEndian(s.Slice(p, 2)),
                    3 => (uint)(s[p] | (s[p + 1] << 8) | (s[p + 2] << 16)),
                    _ => BinaryPrimitives.ReadUInt32LittleEndian(s.Slice(p, 4)),
                };
                int o = (y * w + x) * 4;
                if (alphaOnly)
                {
                    rgba[o] = 0; rgba[o + 1] = 0; rgba[o + 2] = 0;
                    rgba[o + 3] = a.Get(v, 255);
                }
                else if (luminance)
                {
                    byte l = r.Get(v, 0);
                    rgba[o] = l; rgba[o + 1] = l; rgba[o + 2] = l;
                    rgba[o + 3] = a.Get(v, 255);
                }
                else
                {
                    rgba[o] = r.Get(v, 0);
                    rgba[o + 1] = g.Get(v, 0);
                    rgba[o + 2] = b.Get(v, 0);
                    rgba[o + 3] = a.Get(v, 255);
                }
            }
        }
        return (w, h, rgba);
    }

    readonly struct Channel
    {
        readonly uint mask;
        readonly int shift;
        readonly uint max;

        public Channel(uint mask)
        {
            this.mask = mask;
            if (mask == 0) { shift = 0; max = 0; return; }
            shift = BitOperations.TrailingZeroCount(mask);
            int bits = BitOperations.PopCount(mask);
            max = bits >= 32 ? uint.MaxValue : (1u << bits) - 1;
        }

        public byte Get(uint v, byte fallback)
        {
            if (mask == 0) return fallback;
            uint x = (v & mask) >> shift;
            if (max == 255) return (byte)x;
            return (byte)(((ulong)x * 255 + max / 2) / max);
        }
    }

    static uint U32(ReadOnlySpan<byte> s, int at) => BinaryPrimitives.ReadUInt32LittleEndian(s.Slice(at, 4));

    static string FourCCString(uint v)
    {
        Span<char> c = stackalloc char[4];
        for (int i = 0; i < 4; i++)
        {
            byte b = (byte)(v >> (8 * i));
            c[i] = b is >= 32 and < 127 ? (char)b : '?';
        }
        return new string(c);
    }
}
