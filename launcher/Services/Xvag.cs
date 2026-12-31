// Calypso, https://github.com/TheEvilMF/Calypso. Not open source: nobody, and no AI tool, may use this in another project unless PERMISSIONS.md on that page lists it. Free mods for Calypso are fine. See LICENSE.
using System.Buffers.Binary;

namespace Calypso;

/// <summary>What an XVAG stream header says (all values as stored; Seconds = Samples / SampleRate).</summary>
public sealed record XvagInfo(bool BigEndian, int Version, int Channels, int Codec, long Samples, int SampleRate,
                              long DataOffset, long DataSize, int Subsongs, int Layers)
{
    /// <summary>Codec 8 = MPEG (layer III frames).</summary>
    public bool IsMpeg => Codec == Xvag.CodecMpeg;
    /// <summary>One plain stream (mono/stereo, no interleaved layers): its data is a playable MP3 as is.</summary>
    public bool IsSingleStream => Channels is >= 1 and <= 2 && Subsongs <= 1 && Layers <= 1;
    public double Seconds => SampleRate > 0 ? (double)Samples / SampleRate : 0;
}

/// <summary>
/// Sony XVAG audio container (PS3), as used for TM 2012's music (USRDIR\audio\streams\music\*.xvag).
/// Layout (checked on all 62 music files): "XVAG", u32 data offset at +4 (212 for the stereo _mc2 files, 308 for _mc4),
/// flags at +8 (bit 0 of byte 8 set = big-endian, all of them), version byte at +11 (0x60 / 0x61), then tagged chunks from
/// +0x20 ("fmat", "cpan", "mpin", "0000") up to the data. "fmat": channels, codec, samples, samples, interleave factor,
/// sample rate, data size [, subsongs, layers when version 0x61+]. Codec 8 = MPEG: the _mc2 files are one stereo stream of
/// MPEG-1 layer III frames, 48 kHz, that run exactly from the data offset to the end of the file, i.e. a plain MP3.
/// The _mc4 files are two stereo layers interleaved: not playable this way (Songs uses the _mc2 versions only).
/// </summary>
public static class Xvag
{
    public const int CodecMpeg = 8;
    const int MaxHeader = 64 * 1024;

    /// <summary>Reads and parses the header of an XVAG file.</summary>
    /// <exception cref="InvalidDataException">not an XVAG file / broken header</exception>
    public static XvagInfo ReadInfo(string path)
    {
        using var fs = new FileStream(path, FileMode.Open, FileAccess.Read, FileShare.Read, 4096, FileOptions.None);
        return ReadInfo(fs);
    }

    static XvagInfo ReadInfo(FileStream fs)
    {
        long fileLen = fs.Length;
        Span<byte> pre = stackalloc byte[16];
        fs.Position = 0;
        fs.ReadExactly(pre);
        if (pre[0] != (byte)'X' || pre[1] != (byte)'V' || pre[2] != (byte)'A' || pre[3] != (byte)'G')
            throw new InvalidDataException("not an XVAG file");
        bool be = (pre[8] & 1) != 0;
        long dataOffset = Read32(pre, 4, be);
        if (dataOffset < 0x20 || dataOffset > Math.Min(fileLen, MaxHeader))
        {
            // be lenient about the endian flag: try the other byte order before giving up
            long other = Read32(pre, 4, !be);
            if (other < 0x20 || other > Math.Min(fileLen, MaxHeader)) throw new InvalidDataException("bad XVAG data offset " + dataOffset);
            be = !be; dataOffset = other;
        }
        int version = pre[11];

        var hdr = new byte[dataOffset];
        fs.Position = 0;
        fs.ReadExactly(hdr);

        int channels = 0, codec = -1, rate = 0, subsongs = 1, layers = 1;
        long samples = 0, dataSize = 0;
        bool haveFmat = false;
        int p = 0x20;
        while (p + 8 <= hdr.Length)
        {
            uint tag = BinaryPrimitives.ReadUInt32BigEndian(hdr.AsSpan(p, 4));
            long size = Read32(hdr, p + 4, be);
            if (!IsTag(tag) || size < 0 || p + 8 + size > hdr.Length) break;
            if (tag == 0x666D6174 /* fmat */ && size >= 0x1C)
            {
                int c = p + 8;
                channels = (int)Read32(hdr, c + 0x00, be);
                codec = (int)Read32(hdr, c + 0x04, be);
                samples = Read32(hdr, c + 0x08, be);
                rate = (int)Read32(hdr, c + 0x14, be);
                dataSize = Read32(hdr, c + 0x18, be);
                if (size >= 0x24)
                {
                    subsongs = (int)Read32(hdr, c + 0x1C, be);
                    layers = (int)Read32(hdr, c + 0x20, be);
                }
                haveFmat = true;
            }
            p += 8 + (int)size;
        }
        if (!haveFmat) throw new InvalidDataException("XVAG without fmat chunk");
        // The fmat data size is "not always accurate" in the wild; the stream runs to the end of the file in TM's music.
        long toEnd = fileLen - dataOffset;
        if (dataSize <= 0 || dataSize > toEnd) dataSize = toEnd;
        return new XvagInfo(be, version, channels, codec, samples, rate, dataOffset, dataSize, Math.Max(1, subsongs), Math.Max(1, layers));
    }

    /// <summary>
    /// The MP3 inside a single-stream MPEG XVAG: the bytes from the data offset to the end of the file (starting at the
    /// first MPEG frame sync if the data does not begin with one).
    /// </summary>
    /// <exception cref="InvalidDataException">not an XVAG, not MPEG, multi-layer, or no MPEG frame found</exception>
    public static byte[] ExtractMp3(string path)
    {
        using var fs = new FileStream(path, FileMode.Open, FileAccess.Read, FileShare.Read, 1 << 16, FileOptions.SequentialScan);
        var info = ReadInfo(fs);
        if (!info.IsMpeg) throw new InvalidDataException($"XVAG codec {info.Codec} is not MPEG: {Path.GetFileName(path)}");
        if (!info.IsSingleStream)
            throw new InvalidDataException($"XVAG has {info.Channels} channels in {info.Layers} layers (interleaved), not a plain MP3: {Path.GetFileName(path)}");

        long len = fs.Length - info.DataOffset;
        if (len <= 4 || len > int.MaxValue) throw new InvalidDataException("bad XVAG data size " + len);
        var data = new byte[len];
        fs.Position = info.DataOffset;
        fs.ReadExactly(data);

        int sync = FindFrame(data);
        if (sync < 0) throw new InvalidDataException("no MPEG frame in " + Path.GetFileName(path));
        return sync == 0 ? data : data.AsSpan(sync).ToArray();
    }

    /// <summary>Offset of the first plausible MPEG audio frame header within the first 64 KiB, or -1.</summary>
    static int FindFrame(byte[] d)
    {
        int limit = Math.Min(d.Length - 4, 64 * 1024);
        for (int i = 0; i <= limit; i++)
        {
            if (d[i] != 0xFF || (d[i + 1] & 0xE0) != 0xE0) continue;
            int ver = (d[i + 1] >> 3) & 3, layer = (d[i + 1] >> 1) & 3, br = d[i + 2] >> 4, sr = (d[i + 2] >> 2) & 3;
            if (ver != 1 && layer != 0 && br != 15 && sr != 3) return i;
        }
        return -1;
    }

    static bool IsTag(uint t)
    {
        for (int i = 0; i < 4; i++)
        {
            byte b = (byte)(t >> (24 - 8 * i));
            if (!(b is >= (byte)'0' and <= (byte)'9' || b is >= (byte)'A' and <= (byte)'Z' || b is >= (byte)'a' and <= (byte)'z')) return false;
        }
        return true;
    }

    static long Read32(ReadOnlySpan<byte> s, int at, bool be) =>
        be ? BinaryPrimitives.ReadUInt32BigEndian(s.Slice(at, 4)) : BinaryPrimitives.ReadUInt32LittleEndian(s.Slice(at, 4));
}
