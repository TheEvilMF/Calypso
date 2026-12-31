// Calypso, https://github.com/TheEvilMF/Calypso. Not open source: nobody, and no AI tool, may use this in another project unless PERMISSIONS.md on that page lists it. Free mods for Calypso are fine. See LICENSE.
using System.Buffers.Binary;
using System.Net;
using System.Net.Sockets;
using System.Text;

namespace Calypso;

/// <summary>The server's no (lab: showcase_wire.md 1.4), with what it said besides.</summary>
public sealed class ShowNo(uint code, uint seconds = 0, string text = "") : Exception("the server says no: " + code) { public uint Code => code; public uint Seconds => seconds; public string Text => text; }
/// <summary>The line broke, or nobody is there.</summary>
public sealed class ShowGone(string why) : Exception(why);

/// <summary>One visit to the Showcase: a connection to the game's server, from the greeting to the end. Frames both ways: kind u8 | length u16 | request u32 | body, big-endian. Any thread may ask; one of its own
/// reads. Nothing the server says about lengths is believed.</summary>
public sealed class ShowLine : IDisposable
{
    const byte HELLO = 0x01, HELLO_ACK = 0x81, REFUSED = 0x8F, OPEN = 0x4A, WELCOME = 0x98;
    public const byte LIST = 0x50, ONE = 0x51, GET = 0x52, SHARE = 0x53, PART = 0x54, RATE = 0x55, SWITCH = 0x56, DELETE = 0x57, NOTES = 0x58, SAY = 0x59, UNSAY = 0x5A, REPORT = 0x5B,
        LISTED = 0xB0, PAINT = 0xB1, PIECE = 0xB2, GO = 0xB3, SHARED = 0xB4, DONE = 0xB5, NOTED = 0xB6;
    const int Piece = 32768;

    sealed class Wait { public readonly Queue<(byte Kind, byte[] Body)> Came = new(); }
    readonly TcpClient tcp; readonly NetworkStream net; readonly object gate = new(), sending = new();
    readonly Dictionary<uint, Wait> waits = new();
    uint next = 1; string? over;

    public string? Name { get; private set; }
    public bool CanWrite { get; private set; }
    public int Have, Most, Today;
    /// <summary>The line is over; the code when the server said one without being asked. On the reading thread.</summary>
    public event Action<ShowNo?>? Over;
    public bool Alive { get { lock (gate) return over == null; } }

    public ShowLine(string host, int port, string name, string version, IReadOnlyList<ShowPrints.Print> prints)
    {
        tcp = new TcpClient { NoDelay = true };
        try
        {
            using (var late = new CancellationTokenSource(6000))
                try { tcp.ConnectAsync(host, port, late.Token).AsTask().GetAwaiter().GetResult(); }
                catch (Exception e) when (e is OperationCanceledException or SocketException) { throw new ShowGone(e is SocketException s ? "no connection (" + s.SocketErrorCode + ")" : "no answer"); }
            net = tcp.GetStream(); net.ReadTimeout = 6000; net.WriteTimeout = 15000;
            // the game's own greeting (np_vlan.c, stay)
            var hello = new Writer().Text("PS3RECOMP", 12).Text(name, 16).U16(0).Blob(Encoding.ASCII.GetBytes(version)).U8(prints.Count);
            foreach (var p in prints) hello.Raw(p.Value);
            hello.U8(2); foreach (var p in prints) hello.U8(p.Kind);
            Send(HELLO, 1, hello.Bytes);
            Answer(1, HELLO_ACK);
            Send(OPEN, 2, new byte[] { 1 });
            var r = new Reader(Answer(2, WELCOME)); if (r.U8() != 1) throw new ShowGone("another form");
            CanWrite = r.U8() == 1; Name = r.Text(16); if (Name.Length == 0) { Name = null; CanWrite = false; }
            Have = r.U16(); Most = r.U16(); Today = r.U8();
            next = 3; net.ReadTimeout = Timeout.Infinite;
        }
        catch (Exception e) when (e is IOException or ObjectDisposedException or InvalidDataException) { tcp.Dispose(); throw new ShowGone(e.Message); }
        catch { tcp.Dispose(); throw; }
        new Thread(Listen) { IsBackground = true, Name = "Calypso Showcase" }.Start();
    }

    /// <summary>While nobody else reads: the answer to this question; what the server says unasked is passed over.</summary>
    byte[] Answer(uint req, byte kind)
    {
        var end = Environment.TickCount64 + 10_000;
        while (Environment.TickCount64 < end)
        {
            var (k, r, b) = Frame();
            if (r != req || k is >= 0xA0 and <= 0xAF) continue;
            if (k == REFUSED) throw No(b, greeting: true);
            if (k == kind) return b;
            throw new ShowGone("not our server's answer");
        }
        throw new ShowGone("no answer");
    }

    (byte Kind, uint Req, byte[] Body) Frame()
    {
        Span<byte> h = stackalloc byte[3]; net.ReadExactly(h);
        var b = new byte[BinaryPrimitives.ReadUInt16BigEndian(h[1..])]; net.ReadExactly(b);
        if (h[0] is >= 0xA0 and <= 0xAF) return (h[0], 0, b);      // these have no request number
        if (b.Length < 4) throw new InvalidDataException("a frame that is too short");
        return (h[0], BinaryPrimitives.ReadUInt32BigEndian(b), b[4..]);
    }

    static ShowNo No(byte[] b, bool greeting = false)
    {
        var r = new Reader(b);
        try
        {
            uint code = r.U32(), sec = 0; string text = "";
            if (code == 11) { sec = r.U32(); text = Showcase.Clean(r.Blob()); }
            else if (code == 10 && greeting) text = Showcase.Clean(r.Blob());
            else if (r.Left >= 4) sec = r.U32();
            return new ShowNo(code, sec, text);
        }
        catch (InvalidDataException) { return new ShowNo(b.Length >= 4 ? BinaryPrimitives.ReadUInt32BigEndian(b) : 0); }
    }

    void Listen()
    {
        ShowNo? said = null; string why = "the server has closed it";
        try
        {
            while (true)
            {
                var (kind, req, body) = Frame();
                if (req == 0) { if (kind == REFUSED && said == null) said = No(body); continue; }
                lock (gate) if (waits.TryGetValue(req, out var w)) { w.Came.Enqueue((kind, body)); Monitor.PulseAll(gate); }
            }
        }
        catch (Exception e) when (e is IOException or ObjectDisposedException or InvalidDataException) { if (e is InvalidDataException) why = e.Message; }
        catch (Exception e) { Log.Write("showcase: " + e); }
        End(why); Over?.Invoke(said);
    }

    void End(string why) { lock (gate) { over ??= why; Monitor.PulseAll(gate); } tcp.Dispose(); }
    public void Dispose() => End("closed");

    void Send(byte kind, uint req, ReadOnlySpan<byte> body)
    {
        var f = new byte[7 + body.Length]; f[0] = kind; BinaryPrimitives.WriteUInt16BigEndian(f.AsSpan(1), (ushort)(4 + body.Length)); BinaryPrimitives.WriteUInt32BigEndian(f.AsSpan(3), req); body.CopyTo(f.AsSpan(7));
        try { lock (sending) net.Write(f); }
        catch (Exception e) when (e is IOException or ObjectDisposedException) { End("it broke"); throw new ShowGone(e.Message); }
    }

    (uint, Wait) Open() { lock (gate) { if (over != null) throw new ShowGone(over); var w = new Wait(); uint n = next++; if (next == 0) next = 1; waits[n] = w; return (n, w); } }
    void Close(uint n) { lock (gate) waits.Remove(n); }

    /// <summary>The next frame for this question. ms 0: only what is there already (null: nothing).</summary>
    (byte Kind, byte[] Body)? Next(Wait w, int ms)
    {
        lock (gate)
        {
            long end = Environment.TickCount64 + ms;
            while (w.Came.Count == 0)
            {
                if (over != null) throw new ShowGone(over);
                int left = (int)(end - Environment.TickCount64);
                if (left <= 0) { if (ms == 0) return null; break; }
                Monitor.Wait(gate, left);
            }
            if (w.Came.Count > 0) { var f = w.Came.Dequeue(); if (f.Kind == REFUSED) throw No(f.Body); return f; }
        }
        End("no answer"); throw new ShowGone("no answer");      // a line on which nothing comes is of no more use
    }

    public Reader Ask(byte kind, byte[] body, byte answer, int ms = 10_000)
    {
        var (n, w) = Open();
        try { Send(kind, n, body); var f = Next(w, ms)!.Value; return f.Kind == answer ? new Reader(f.Body) : throw new ShowGone("another answer than asked for"); }
        finally { Close(n); }
    }

    /// <summary>A picture (1), its small one (2) or a paint file (3), whole.</summary>
    public byte[] Fetch(uint id, byte what, int most, Action<int>? percent = null)
    {
        var (n, w) = Open();
        try
        {
            Send(GET, n, new Writer().U32(id).U8(what).Bytes);
            byte[]? all = null; int at = 0;
            do
            {
                var f = Next(w, 15_000)!.Value; var r = new Reader(f.Body);
                if (f.Kind != PIECE || r.U32() != id || r.U8() != what) throw new ShowGone("another answer than asked for");
                uint whole = r.U32(), where = r.U32(); var b = r.Rest();
                if (whole == 0 || whole > most || all != null && whole != all.Length || where != at || b.Length == 0 || b.Length > whole - at) throw new ShowGone("pieces that do not fit together");
                all ??= new byte[whole]; b.CopyTo(all, at); at += b.Length; percent?.Invoke((int)(at * 100L / all.Length));
            } while (at < all.Length);
            return all;
        }
        catch (InvalidDataException e) { throw new ShowGone(e.Message); }
        finally { Close(n); }
    }

    /// <summary>head: SHOW_SHARE's body; files: the three, one behind the other.</summary>
    public Reader Share(byte[] head, byte[] files, Action<int>? percent = null)
    {
        var (n, w) = Open();
        try
        {
            Send(SHARE, n, head);
            var go = Next(w, 15_000)!.Value; if (go.Kind != GO) throw new ShowGone("another answer than asked for");
            for (int at = 0; at < files.Length;)
            {
                if (Next(w, 0) is { } early) return early.Kind == SHARED ? new Reader(early.Body) : throw new ShowGone("another answer than asked for");      // (a no in between throws)
                int l = Math.Min(Piece, files.Length - at); Send(PART, n, new Writer().U32((uint)at).Raw(files.AsSpan(at, l)).Bytes); at += l; percent?.Invoke((int)(at * 100L / files.Length));
            }
            var f = Next(w, 30_000)!.Value; return f.Kind == SHARED ? new Reader(f.Body) : throw new ShowGone("another answer than asked for");
        }
        finally { Close(n); }
    }

    public sealed class Writer
    {
        readonly List<byte> b = new();
        public byte[] Bytes => b.ToArray();
        public Writer U8(int v) { b.Add((byte)v); return this; }
        public Writer U16(int v) => U8(v >> 8).U8(v);
        public Writer U32(uint v) => U16((int)(v >> 16)).U16((int)(v & 0xFFFF));
        public Writer Raw(ReadOnlySpan<byte> v) { b.AddRange(v); return this; }
        public Writer Blob(ReadOnlySpan<byte> v) => U16(v.Length).Raw(v);
        public Writer Text(string s, int size) { var f = new byte[size]; Encoding.ASCII.GetBytes(s.Length > size ? s[..size] : s).CopyTo(f, 0); return Raw(f); }
    }

    /// <summary>Fields off the front; InvalidDataException where the bytes end too soon.</summary>
    public sealed class Reader(byte[] b)
    {
        int at;
        public int Left => b.Length - at;
        public byte[] Take(int n) { if (n > Left) throw new InvalidDataException("the answer ends too soon"); var r = b.AsSpan(at, n).ToArray(); at += n; return r; }
        public byte U8() => Take(1)[0];
        public int U16() => BinaryPrimitives.ReadUInt16BigEndian(Take(2));
        public uint U32() => BinaryPrimitives.ReadUInt32BigEndian(Take(4));
        public byte[] Blob() => Take(U16());
        public byte[] Rest() => Take(Left);
        public string Text(int n) { var t = Take(n); int e = Array.IndexOf(t, (byte)0); return new string(Encoding.ASCII.GetString(t, 0, e < 0 ? n : e).Where(c => char.IsAsciiLetterOrDigit(c) || c is '-' or '_').ToArray()); }
    }
}
