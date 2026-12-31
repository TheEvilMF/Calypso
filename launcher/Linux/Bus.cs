// Calypso, https://github.com/TheEvilMF/Calypso. Not open source: nobody, and no AI tool, may use this in another project unless PERMISSIONS.md on that page lists it. Free mods for Calypso are fine. See LICENSE.
using System.Buffers.Binary;
using System.Collections.Concurrent;
using System.Net.Sockets;
using System.Runtime.InteropServices;
using System.Text;

namespace Calypso;

/// <summary>The desktop's own line between programs (D-Bus, the bus of this session), as much of it as the music needs: calling somebody and reading the answer. Written by ourselves, so no other program has to be
/// there for it (busctl, gdbus, playerctl) and nothing that a player says ever comes near a command line. What comes in is a stranger's: every length is checked against what is there.</summary>
sealed class Bus : IDisposable
{
    const int Most = 8 << 20;                                    // a larger message is no answer to anything asked here
    readonly Socket socket; readonly object sending = new(); uint last;
    readonly ConcurrentDictionary<uint, TaskCompletionSource<object?[]>> asked = new();
    public bool Alive { get; private set; } = true;

    /// <summary>Null: there is no such bus here, or it does not take us.</summary>
    public static Bus? Open(out string why)
    {
        why = "no bus of this session";
        var all = Environment.GetEnvironmentVariable("DBUS_SESSION_BUS_ADDRESS"); if (string.IsNullOrEmpty(all)) all = Environment.GetEnvironmentVariable("XDG_RUNTIME_DIR") is { Length: > 0 } d ? "unix:path=" + d + "/bus" : "";
        foreach (var one in all.Split(';'))
        {
            if (!one.StartsWith("unix:", StringComparison.Ordinal)) continue; string? at = null;
            foreach (var kv in one[5..].Split(',')) { var p = kv.Split('=', 2); if (p.Length == 2 && p[0] is "path" or "abstract") at = (p[0] == "abstract" ? "\0" : "") + Uri.UnescapeDataString(p[1]); }
            if (at == null) continue; Socket? s = null;
            try { s = new Socket(AddressFamily.Unix, SocketType.Stream, ProtocolType.Unspecified); s.Connect(new UnixDomainSocketEndPoint(at)); return new Bus(s); }
            catch (Exception e) when (e is SocketException or IOException or ArgumentException or InvalidDataException or TimeoutException) { why = e.Message; s?.Dispose(); }
        }
        return null;
    }

    [DllImport("libc")] static extern uint geteuid();
    Bus(Socket s)
    {
        socket = s; s.ReceiveTimeout = s.SendTimeout = 3000;
        s.Send(Encoding.ASCII.GetBytes("\0AUTH EXTERNAL " + Convert.ToHexString(Encoding.ASCII.GetBytes(geteuid().ToString())) + "\r\n"));
        var l = new StringBuilder(); var b = new byte[1]; while (l.Length < 512 && (l.Length == 0 || l[^1] != '\n')) { if (s.Receive(b) != 1) throw new InvalidDataException("it hung up"); l.Append((char)b[0]); }
        if (!l.ToString().StartsWith("OK ", StringComparison.Ordinal)) throw new InvalidDataException("it does not take us");
        s.Send("BEGIN\r\n"u8); s.ReceiveTimeout = 0;
        new Thread(Read) { IsBackground = true, Name = "Calypso bus" }.Start();
        if (!Call("org.freedesktop.DBus", "/org/freedesktop/DBus", "org.freedesktop.DBus", "Hello").Wait(3000)) { Dispose(); throw new TimeoutException("it does not answer"); }
    }
    public void Dispose()
    {
        Alive = false; socket.Dispose(); foreach (var k in asked.Keys) if (asked.TryRemove(k, out var t)) t.TrySetException(new IOException("the bus is gone"));
    }

    // ---------------- calling ----------------
    /// <summary>signature: s and u, and v, which takes a double here (a volume).</summary>
    public Task<object?[]> Call(string to, string path, string face, string what, string signature = "", params object[] args)
    {
        var body = new Writer(); for (int i = 0; i < args.Length; i++) switch (signature[i]) { case 's': body.Text((string)args[i]); break; case 'u': body.Word((uint)args[i]); break; case 'v': body.Signature("d"); body.Double((double)args[i]); break; default: throw new ArgumentException(signature); }
        var done = new TaskCompletionSource<object?[]>(TaskCreationOptions.RunContinuationsAsynchronously); _ = done.Task.ContinueWith(t => _ = t.Exception, TaskContinuationOptions.OnlyOnFaulted);
        lock (sending)
        {
            var n = ++last; var m = new Writer(); m.Byte((byte)'l'); m.Byte(1); m.Byte(2); m.Byte(1); m.Word((uint)body.Length); m.Word(n);      // a call; 2: nobody is started for it
            int at = m.Length; m.Word(0); m.Align(8); int from = m.Length;
            void Field(byte code, string kind, string v) { m.Align(8); m.Byte(code); m.Signature(kind); if (kind == "g") m.Signature(v); else m.Text(v); }
            Field(1, "o", path); Field(2, "s", face); Field(3, "s", what); Field(6, "s", to); if (signature.Length > 0) Field(8, "g", signature);
            m.Patch(at, (uint)(m.Length - from)); m.Align(8); m.Raw(body.Bytes); asked[n] = done;
            try { var b = m.Bytes; for (int sent = 0; sent < b.Length;) sent += socket.Send(b, sent, b.Length - sent, SocketFlags.None); }
            catch (Exception e) when (e is SocketException or ObjectDisposedException) { asked.TryRemove(n, out _); done.TrySetException(new IOException("the bus is gone")); Alive = false; }
            if (!Alive && asked.TryRemove(n, out _)) done.TrySetException(new IOException("the bus is gone"));
        }
        return done.Task;
    }

    sealed class Writer
    {
        readonly List<byte> b = []; public int Length => b.Count; public byte[] Bytes => b.ToArray();
        public void Align(int n) { while (b.Count % n != 0) b.Add(0); }
        public void Byte(byte v) => b.Add(v);
        public void Word(uint v) { Align(4); Span<byte> t = stackalloc byte[4]; BinaryPrimitives.WriteUInt32LittleEndian(t, v); b.AddRange(t); }
        public void Double(double v) { Align(8); Span<byte> t = stackalloc byte[8]; BinaryPrimitives.WriteDoubleLittleEndian(t, v); b.AddRange(t); }
        public void Text(string s) { var t = Encoding.UTF8.GetBytes(s); Word((uint)t.Length); b.AddRange(t); b.Add(0); }
        public void Signature(string s) { b.Add((byte)s.Length); b.AddRange(Encoding.ASCII.GetBytes(s)); b.Add(0); }
        public void Raw(byte[] v) => b.AddRange(v);
        public void Patch(int at, uint v) { Span<byte> t = stackalloc byte[4]; BinaryPrimitives.WriteUInt32LittleEndian(t, v); for (int i = 0; i < 4; i++) b[at + i] = t[i]; }
    }

    // ---------------- what comes back ----------------
    void Fill(byte[] b, int from, int n) { while (n > 0) { int got = socket.Receive(b, from, n, SocketFlags.None); if (got <= 0) throw new IOException("the bus hung up"); from += got; n -= got; } }
    void Read()
    {
        try
        {
            var head = new byte[16];
            while (true)
            {
                Fill(head, 0, 16); if (head[0] != 'l' || head[3] != 1) throw new InvalidDataException("not a message");
                uint body = BinaryPrimitives.ReadUInt32LittleEndian(head.AsSpan(4)), fields = BinaryPrimitives.ReadUInt32LittleEndian(head.AsSpan(12)); if (body > Most || fields > 1 << 16) throw new InvalidDataException("a message of " + body + " bytes");
                int start = (16 + (int)fields + 7) & ~7; var all = new byte[start + (int)body]; head.CopyTo(all, 0); Fill(all, 16, all.Length - 16);
                if (head[1] is not (2 or 3)) continue;           // an answer, an error; whatever else is said is not for us
                TaskCompletionSource<object?[]>? t = null;
                try
                {
                    var r = new Reader(all, 16, 16 + (int)fields); uint reply = 0; string sig = "", error = "";
                    while (r.At < 16 + (int)fields) { r.Align(8); var code = r.Byte(); var v = r.Variant(0); if (code == 5 && v is uint u) reply = u; else if (code == 8 && v is string g) sig = g; else if (code == 4 && v is string e) error = e; }
                    if (!asked.TryRemove(reply, out t)) continue;
                    if (head[1] == 3) { t.TrySetException(new IOException(error)); continue; }
                    r = new Reader(all, start, all.Length); var o = new List<object?>(); for (int i = 0; i < sig.Length;) o.Add(r.One(sig, ref i, 0)); t.TrySetResult(o.ToArray());
                }
                catch (Exception e) when (e is InvalidDataException or ArgumentException) { t?.TrySetException(new IOException("an answer that makes no sense: " + e.Message)); }
            }
        }
        catch (Exception e) when (e is SocketException or IOException or InvalidDataException or ObjectDisposedException) { if (Alive) Log.Write("bus: " + e.Message); }
        Dispose();
    }

    /// <summary>Values as their signature says: numbers, bool, string, List&lt;object?&gt; for an array, Dictionary&lt;string, object?&gt; for a dictionary with names, object?[] for a structure; what is in a variant without the variant.</summary>
    sealed class Reader(byte[] b, int from, int end)
    {
        public int At = from; readonly int zero = from & 7;      // (both parts of a message begin at a multiple of eight)
        const int Deep = 24;
        public void Align(int n) { At = (At + n - 1) / n * n; if (At > end || zero != 0) throw new InvalidDataException("cut off"); }
        ReadOnlySpan<byte> Take(int n) { if (n < 0 || n > end - At) throw new InvalidDataException("cut off"); var s = b.AsSpan(At, n); At += n; return s; }
        public byte Byte() => Take(1)[0];
        uint Word() { Align(4); return BinaryPrimitives.ReadUInt32LittleEndian(Take(4)); }
        string Text(uint n) { if (n > int.MaxValue) throw new InvalidDataException("cut off"); var s = Encoding.UTF8.GetString(Take((int)n)); Take(1); return s; }
        public object? Variant(int deep) { var sig = Text(Byte()); int i = 0; var v = One(sig, ref i, deep + 1); if (i != sig.Length) throw new InvalidDataException("signature"); return v; }
        static char Kind(string s, int i) => i < s.Length ? s[i] : throw new InvalidDataException("signature");
        /// <summary>Past one whole type.</summary>
        static void Skip(string s, ref int i, int deep)
        {
            if (deep > Deep) throw new InvalidDataException("too deep"); var c = Kind(s, i++);
            if (c == 'a') Skip(s, ref i, deep + 1); else if (c is '(' or '{') { var stop = c == '(' ? ')' : '}'; while (Kind(s, i) != stop) Skip(s, ref i, deep + 1); i++; }
        }
        static int Wide(char c) => c switch { 'n' or 'q' => 2, 'b' or 'i' or 'u' or 's' or 'o' or 'a' or 'h' => 4, 'x' or 't' or 'd' or '(' or '{' => 8, _ => 1 };
        public object? One(string s, ref int i, int deep)
        {
            if (deep > Deep) throw new InvalidDataException("too deep"); var c = Kind(s, i++);
            switch (c)
            {
                case 'y': return Byte();
                case 'b': return Word() != 0;
                case 'n': Align(2); return BinaryPrimitives.ReadInt16LittleEndian(Take(2));
                case 'q': Align(2); return BinaryPrimitives.ReadUInt16LittleEndian(Take(2));
                case 'i': return (int)Word();
                case 'u': case 'h': return Word();
                case 'x': Align(8); return BinaryPrimitives.ReadInt64LittleEndian(Take(8));
                case 't': Align(8); return BinaryPrimitives.ReadUInt64LittleEndian(Take(8));
                case 'd': Align(8); return BinaryPrimitives.ReadDoubleLittleEndian(Take(8));
                case 's': case 'o': return Text(Word());
                case 'g': return Text(Byte());
                case 'v': return Variant(deep);
                case '(': { Align(8); var l = new List<object?>(); while (Kind(s, i) != ')') l.Add(One(s, ref i, deep + 1)); i++; return l.ToArray(); }
                case 'a':
                {
                    uint n = Word(); int item = i; Skip(s, ref i, deep + 1); var first = Kind(s, item); Align(Wide(first)); if (n > end - At) throw new InvalidDataException("cut off"); int stop = At + (int)n;
                    if (first == '{')
                    {
                        var d = new Dictionary<string, object?>(StringComparer.Ordinal);
                        while (At < stop) { Align(8); int k = item + 1; var key = One(s, ref k, deep + 1); var v = One(s, ref k, deep + 1); if (key is string name) d[name] = v; }
                        if (At != stop) throw new InvalidDataException("cut off"); return d;
                    }
                    var l = new List<object?>(); while (At < stop) { int k = item, was = At; l.Add(One(s, ref k, deep + 1)); if (At == was) throw new InvalidDataException("signature"); }
                    if (At != stop) throw new InvalidDataException("cut off"); return l;
                }
                default: throw new InvalidDataException("signature");
            }
        }
    }
}
