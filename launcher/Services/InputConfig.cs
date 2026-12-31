// Calypso, https://github.com/TheEvilMF/Calypso. Not open source: nobody, and no AI tool, may use this in another project unless PERMISSIONS.md on that page lists it. Free mods for Calypso are fine. See LICENSE.
using System.Globalization;
using System.Runtime.InteropServices;
using System.Text;
using System.Text.Json.Nodes;
using System.Text.RegularExpressions;

namespace Calypso;

/// <summary>
/// The player's controller settings: input.cfg next to play.bat (the game gets it as PAD_CONFIG and reads it once, when it
/// starts; ps3recomp libs\input\cellPad.c, pad_cfg_load). Lines are "key=value"; '#' starts a note. The Controls page
/// changes the numbers and the button map here; everything else in the file (notes, key.* keyboard lines) is kept as it
/// is. A missing input.cfg is made from input.cfg.example (all of it commented out) on the first change.
/// Read the same way the game does: the key up to '=' or a space (case as written: the game compares exactly, apart
/// from the button after "pad.", which it upper-cases), the value one word, upper-cased.
/// </summary>
public static class InputConfig
{
    /// <summary>The numeric settings, their range (what the game accepts; outside it the game uses its default) and default.</summary>
    static readonly (string Key, double Min, double Max, double Default, int Decimals)[] numbers =
    {
        ("deadzone_left", 0, 90, 0, 0),
        ("deadzone_right", 0, 90, 0, 0),
        ("stick_curve", 0.2, 5, 1.0, 2),
        ("sensitivity_right", 10, 400, 100, 0),
        ("invert_right_y", 0, 1, 0, 0),
        ("trigger_threshold", 0, 254, 30, 0),
        ("vibration", 0, 200, 100, 0),
        ("trigger_effects", 0, 200, 100, 0),
        ("light_bar", 0, 1, 1, 0),
        ("rear_view", 0, 1, 1, 0),
        ("mouse_speed", 5, 1000, 100, 0),
        ("mouse_invert_y", 0, 1, 0, 0),
    };

    /// <summary>A deadzone may also be the word "fine" (the game's own deadzone is passed over: cellPad.c); the page has it as this number.</summary>
    const int Fine = -1;
    static bool IsDeadzone(string key) => key is "deadzone_left" or "deadzone_right";

    /// <summary>The settings that are a word: what they take (the first is the default).</summary>
    static readonly (string Key, string[] Values)[] words =
    {
        ("prompts", new[] { "auto", "xbox", "ps", "switch", "keys" }),
        ("touch_pad", new[] { "map", "camera", "off" }),
        ("talk_button", new[] { "back", "ls", "rs", "none", "a", "b", "x", "y", "lb", "rb", "lt", "rt", "start", "up", "down", "left", "right" }),
        ("mouse_stick", new[] { "right", "left", "off" }),
    };

    /// <summary>The keyboard and mouse when input.cfg names no key (the game's own list: cellPad.c, pad_cfg_default_keys).
    /// When: drive, fly, menu, or key = always. The letters are places on the keyboard (places).</summary>
    static readonly (string When, string Key, string To)[] keyDefaults =
    {
        ("drive", "W", "GAS"), ("drive", "S", "REVERSE"), ("drive", "A", "LS_LEFT"), ("drive", "D", "LS_RIGHT"), ("drive", "SPACE", "TURN"),
        ("drive", "SHIFT", "TURBO"), ("drive", "CTRL", "BRAKE"), ("drive", "F", "JUMP"),
        ("drive", "MOUSE1", "FIRE"), ("drive", "MOUSE2", "SIDEARM"), ("drive", "Q", "PREV"), ("drive", "E", "NEXT"), ("drive", "WHEELUP", "PREV"),
        ("drive", "WHEELDOWN", "NEXT"), ("drive", "R", "SPECIAL"), ("drive", "C", "TARGET"), ("drive", "MOUSE3", "TARGET"), ("drive", "ENTER", "FIRE"), ("drive", "X", "DETONATE"), ("drive", "G", "DASH"), ("drive", "B", "REARVIEW"), ("drive", "MOUSE4", "REARVIEW"),
        ("fly", "W", "LS_UP"), ("fly", "S", "LS_DOWN"), ("fly", "SPACE", "FLYUP"), ("fly", "CTRL", "FLYDOWN"), ("fly", "SHIFT", "L3"),
        ("drive", "1", "UP"), ("drive", "2", "RIGHT"), ("drive", "3", "DOWN"), ("drive", "4", "LEFT"),
        ("key", "UP", "UP"), ("key", "DOWN", "DOWN"), ("key", "LEFT", "LEFT"), ("key", "RIGHT", "RIGHT"),
        ("key", "T", "TALK"), ("key", "TAB", "SELECT"), ("drive", "V", "SELECT"), ("key", "P", "START"), ("drive", "ESC", "START"),
        ("menu", "ENTER", "CROSS"), ("menu", "SPACE", "CROSS"), ("menu", "ESC", "CIRCLE"), ("menu", "BACKSPACE", "CIRCLE"), ("menu", "F", "SQUARE"),
        ("menu", "W", "UP"), ("menu", "S", "DOWN"), ("menu", "A", "LEFT"), ("menu", "D", "RIGHT"), ("menu", "1", "L2"), ("menu", "2", "R2"),
        ("menu", "Q", "L1"), ("menu", "E", "R1"), ("menu", "R", "TRIANGLE"), ("menu", "C", "L3"), ("menu", "V", "R3"),
    };

    /// <summary>Where these letters are on a US keyboard (scan codes): the default keys are the same places on every keyboard, as in the
    /// game, so a French one has Z Q S D for W A S D.</summary>
    static readonly Dictionary<string, int> places = new(StringComparer.Ordinal)
    {
        ["Q"] = 0x10, ["W"] = 0x11, ["E"] = 0x12, ["R"] = 0x13, ["A"] = 0x1E, ["S"] = 0x1F, ["D"] = 0x20, ["F"] = 0x21, ["G"] = 0x22, ["X"] = 0x2D, ["C"] = 0x2E, ["V"] = 0x2F,
    };

    /// <summary>The keys with another sign on other keyboards: name, Windows' number for it, the sign on a US keyboard.</summary>
    static readonly (string Name, int Vk, char Us)[] signKeys =
    {
        ("COMMA", 0xBC, ','), ("PERIOD", 0xBE, '.'), ("MINUS", 0xBD, '-'), ("PLUS", 0xBB, '='), ("SEMICOLON", 0xBA, ';'), ("SLASH", 0xBF, '/'), ("GRAVE", 0xC0, '`'),
        ("LBRACKET", 0xDB, '['), ("BACKSLASH", 0xDC, '\\'), ("RBRACKET", 0xDD, ']'), ("QUOTE", 0xDE, '\''), ("LESS", 0xE2, '\\'),
    };

    static readonly HashSet<string> keyNames = new(
        Enumerable.Range('A', 26).Concat(Enumerable.Range('0', 10)).Select(c => ((char)c).ToString())
            .Concat(Enumerable.Range(1, 12).Select(i => "F" + i)).Concat(Enumerable.Range(0, 10).Select(i => "NUM" + i))
            .Concat(new[] { "UP", "DOWN", "LEFT", "RIGHT", "SPACE", "ENTER", "TAB", "ESC", "SHIFT", "CTRL", "ALT", "BACKSPACE", "MOUSE1", "MOUSE2", "MOUSE3",
                "MOUSE4", "MOUSE5", "WHEELUP", "WHEELDOWN", "CAPSLOCK", "INSERT", "DELETE", "HOME", "END", "PAGEUP", "PAGEDOWN",
                "NUMPLUS", "NUMMINUS", "NUMPERIOD", "NUMSTAR", "NUMSLASH" }).Concat(signKeys.Select(s => s.Name)), StringComparer.Ordinal);

    /// <summary>What somebody can do who only watches a match: the word (watch.E=NEXT, watchpad.RB=NEXT), the usual key, the usual button of a controller ("" = its stick). The game's list: cellPad.c, s_watch_act.
    /// ESC and START are the match's menu there, always; the wheel moves the camera.</summary>
    static readonly (string To, string Key, string Pad)[] watchDefaults =
    {
        ("NEXT", "E", "RB"), ("PREV", "Q", "LB"), ("CAMERA", "C", "Y"), ("FREE", "V", "X"), ("DIRECTOR", "SPACE", "A"), ("MAP", "M", "BACK"), ("BOARD", "1", "UP"), ("NAMES", "2", "RIGHT"), ("KILLS", "3", "DOWN"), ("PLATE", "4", "LEFT"),
        ("CLEAN", "H", "RS"), ("KEYS", "I", "B"), ("FAST", "SHIFT", "LS"), ("UP", "R", "RT"), ("DOWN", "F", "LT"), ("FORWARD", "W", ""), ("BACK", "S", ""), ("LEFT", "A", ""), ("RIGHT", "D", ""), ("SLOW", "CTRL", ""),
    };
    static bool WatchKey(string key, string to) => Parts(key) is { } parts && parts.All(k => k != "ESC" && !k.StartsWith("WHEEL", StringComparison.Ordinal)) && IsInput(key, keyNames.Contains) && watchDefaults.Any(w => w.To == to);
    const int MaxWatchKeys = 40;     // (the game's)

    /// <summary>What a key or a controller's button can do besides a PS3 button (a key also two: L1+R1): a stick's direction, or an action of the game's (cellPad.c, pad_cfg_ps3_button).</summary>
    static readonly HashSet<string> keyActions = new(StringComparer.Ordinal)
    {
        "LS_UP", "LS_DOWN", "LS_LEFT", "LS_RIGHT", "RS_UP", "RS_DOWN", "RS_LEFT", "RS_RIGHT",
        "GAS", "REVERSE", "BRAKE", "TURN", "TURBO", "JUMP", "FIRE", "SIDEARM", "PREV", "NEXT", "SPECIAL", "TARGET", "DETONATE", "FLYUP", "FLYDOWN", "DASH", "TALK",
        "REVTURBO", "DROP", "REARVIEW", "LIGHTS", "DOORS", "REARFREEZE", "SUPERMINE", "ABSORB", "MAP",
    };
    /// <summary>What pad.&lt;button&gt; takes. The talk button has a setting of its own (talk_button).</summary>
    static bool PadTarget(string v) => ps3Buttons.Contains(v) || (keyActions.Contains(v) && v != "TALK");
    const int MaxKeys = 128;     // (the game's)

    /// <summary>An input is more than a button or a key pressed once: "B*2" twice quickly, "LB+B" the second while the first is held; a controller's sticks have four directions each (cellPad.c, pad_cfg_input).
    /// A Calypso before 1.1.9 passes over such lines.</summary>
    static string[] Parts(string s) => s.EndsWith("*2", StringComparison.Ordinal) ? new[] { s[..^2] } : s.Split('+');
    static bool IsInput(string s, Func<string, bool> one) => Parts(s) is { Length: 1 or 2 } p && p.All(one) && (p.Length == 1 || p[0] != p[1]);
    static readonly string[] ways = { "LS_UP", "LS_DOWN", "LS_LEFT", "LS_RIGHT", "RS_UP", "RS_DOWN", "RS_LEFT", "RS_RIGHT" };
    /// <summary>One of the controller's inputs that is no button pressed once.</summary>
    static bool MoreInput(string s) => !padDefaults.Any(p => p.Pad == s) && IsInput(s, b => ways.Contains(b) || padDefaults.Any(p => p.Pad == b));
    static bool MoreWatch(string s) => MoreInput(s) && !Parts(s).Contains("START");
    const int MaxMore = 64;     // (the game's)

    static bool KeyLine(string k, out string when, out string key)
    {
        when = key = "";
        var dot = k.IndexOf('.');
        if (dot < 0) return false;
        when = k[..dot]; key = k[(dot + 1)..].ToUpperInvariant();
        return when is "key" or "drive" or "fly" or "menu" or "watch";
    }
    /// <summary>In menus Esc, Enter and the arrows always do the same, whatever the file says: the game puts a map right that takes them
    /// away (cellPad.c, pad_cfg_fixed_keys), and the page shows it the way the game plays it.</summary>
    static void FixedKeys(JsonArray keys)
    {
        foreach (var (key, to) in new[] { ("ESC", "CIRCLE"), ("ENTER", "CROSS"), ("UP", "UP"), ("DOWN", "DOWN"), ("LEFT", "LEFT"), ("RIGHT", "RIGHT") })
        {
            var there = false;
            for (int i = 0; i < keys.Count; i++)
            {
                if (keys[i] is JsonObject two && (string?)two["key"] is { } name && name != key && Parts(name).Contains(key) && (string?)two["when"] is "menu" or "key") { if ((string?)two["when"] == "menu") keys.RemoveAt(i--); else two["when"] = "drive"; continue; }
                if (keys[i] is not JsonObject k || (string?)k["key"] != key || (string?)k["when"] is "drive" or "fly") continue;
                if ((string?)k["to"] == to) there = true;
                else if ((string?)k["when"] == "menu") keys.RemoveAt(i--);
                else k["when"] = "drive";
            }
            if (!there) keys.Add(new JsonObject { ["when"] = "menu", ["key"] = key, ["to"] = to });
        }
    }
    /// <summary>A map from before there was voice chat: T talks when nothing else is on T, as in the game (cellPad.c, pad_cfg_talk).</summary>
    static void TalkKey(JsonArray keys)
    {
        if (!keys.Any(k => (string?)k!["to"] == "TALK" || (string?)k["key"] == "T") && keys.Count < MaxKeys) keys.Add(new JsonObject { ["when"] = "key", ["key"] = "T", ["to"] = "TALK" });
    }
    /// <summary>A map from before there was a rear view: B and mouse button 4 look back when nothing else is on them, as in the game (cellPad.c, pad_cfg_rear).</summary>
    static void RearKeys(JsonArray keys)
    {
        if (keys.Any(k => (string?)k!["to"] == "REARVIEW")) return;
        foreach (var key in new[] { "B", "MOUSE4" })
            if (!keys.Any(k => (string?)k!["key"] == key && (string?)k["when"] != "menu") && keys.Count < MaxKeys) keys.Add(new JsonObject { ["when"] = "drive", ["key"] = key, ["to"] = "REARVIEW" });
    }
    static bool KeyTarget(string v) => keyActions.Contains(v) || ps3Buttons.Contains(v) || (v.Contains('+') && v.Split('+') is { Length: 2 } two && two.All(b => b != "NONE" && ps3Buttons.Contains(b)));

    /// <summary>The controller's buttons (XInput positions; pad.&lt;button&gt;) and the PS3 button each gives by default.</summary>
    static readonly (string Pad, string Ps3)[] padDefaults =
    {
        ("A", "CROSS"), ("B", "CIRCLE"), ("X", "SQUARE"), ("Y", "TRIANGLE"), ("LB", "L1"), ("RB", "R1"), ("LT", "L2"), ("RT", "R2"),
        ("BACK", "SELECT"), ("START", "START"), ("LS", "L3"), ("RS", "R3"), ("UP", "UP"), ("DOWN", "DOWN"), ("LEFT", "LEFT"), ("RIGHT", "RIGHT"),
    };

    static readonly HashSet<string> ps3Buttons = new(StringComparer.Ordinal)
    {
        "CROSS", "CIRCLE", "SQUARE", "TRIANGLE", "L1", "R1", "L2", "R2", "L3", "R3", "START", "SELECT", "UP", "DOWN", "LEFT", "RIGHT", "NONE",
    };

    static readonly object gate = new();

    /// <summary>What the Controls page shows: {exists, path, values:{key: number (as the file gives it, else the
    /// default)}, given:[keys the file sets], pad:[{button:'A', ps3:'CROSS'}, ...] (every controller button, the file's
    /// map over the defaults), more:[{button:'B*2', ps3:'REVTURBO'}, ...] (its other inputs that do something), watchPad, watchMore: the same while watching (to), keys:[{when:'drive', key:'W', to:'GAS'}, ...] (the file's keyboard lines, else the defaults),
    /// keyLines:n (keyboard lines in the file), signs:[{key:'SEMICOLON', text:'\u00DC'}, ...] (what stands on this keyboard's keys where
    /// it is not the US sign)}.</summary>
    public static JsonObject Read()
    {
        var file = Paths.InputConfig;
        var values = new JsonObject();
        var given = new JsonArray();
        var map = padDefaults.ToDictionary(p => p.Pad, p => p.Ps3, StringComparer.Ordinal);
        foreach (var n in numbers) values[n.Key] = n.Default;
        foreach (var w in words) values[w.Key] = w.Values[0];
        var keys = new JsonArray();
        int keyLines = 0, watchLines = 0;
        var watch = new JsonArray();      // (after the others: their own rules do not count for these)
        var more = new Dictionary<string, string>(StringComparer.Ordinal); var watchMore = new Dictionary<string, string>(StringComparer.Ordinal);
        var watchMap = watchDefaults.Where(w => w.Pad != "").ToDictionary(w => w.Pad, w => w.To, StringComparer.Ordinal);
        bool exists = false;
        lock (gate)
        {
            try
            {
                exists = File.Exists(file);
                if (exists)
                {
                    foreach (var raw in File.ReadAllLines(file))
                    {
                        if (!Parse(raw, out var k, out var v)) continue;
                        var num = Array.FindIndex(numbers, n => n.Key == k);
                        if (num >= 0)
                        {
                            if (k == "rear_view") v = v.ToUpperInvariant() switch { "OFF" or "NO" or "FALSE" or "NONE" => "0", "ON" or "YES" or "TRUE" => "1", _ => v };      // (the game takes these words)
                            var fine = IsDeadzone(k) && v.Equals("fine", StringComparison.OrdinalIgnoreCase);
                            if (double.TryParse(fine ? Fine.ToString(CultureInfo.InvariantCulture) : v, NumberStyles.Float, CultureInfo.InvariantCulture, out var d) && double.IsFinite(d) && (fine || d >= 0 || !IsDeadzone(k)))
                            {
                                values[k] = d;
                                if (!given.Any(g => (string?)g == k)) given.Add(k);
                            }
                        }
                        else if (k.StartsWith("pad.", StringComparison.Ordinal))
                        {
                            var b = k[4..].ToUpperInvariant();
                            if (map.ContainsKey(b) && PadTarget(v)) map[b] = v;
                            else if (MoreInput(b) && (PadTarget(v) || v == "TALK")) { if (v == "NONE") more.Remove(b); else if (more.ContainsKey(b) || more.Count < MaxMore) more[b] = v; }
                            else if (map.ContainsKey(b) && v == "TALK") values["talk_button"] = b.ToLowerInvariant();      // (the setting's other name)
                        }
                        else if (k.StartsWith("watchpad.", StringComparison.Ordinal))
                        {
                            if (MoreWatch(k[9..].ToUpperInvariant()) && watchDefaults.Any(w => w.To == v && w.Pad != "")) watchMore[k[9..].ToUpperInvariant()] = v;
                            else if (watchMap.ContainsKey(k[9..].ToUpperInvariant()) && watchDefaults.Any(w => w.To == v && w.Pad != "")) watchMap[k[9..].ToUpperInvariant()] = v;
                        }
                        else if (Array.FindIndex(words, w => w.Key == k) is var wi && wi >= 0)
                        {
                            var word = v.ToLowerInvariant();
                            if (words[wi].Values.Contains(word)) { values[k] = word; if (!given.Any(g => (string?)g == k)) given.Add(k); }
                        }
                        else if (KeyLine(k, out var when, out var key) && when == "watch")
                        {
                            watchLines++;
                            if (WatchKey(key, v) && watch.Count < MaxWatchKeys) watch.Add(new JsonObject { ["when"] = when, ["key"] = key, ["to"] = v });
                        }
                        else if (when is "key" or "drive" or "fly" or "menu")
                        {
                            keyLines++;
                            if (IsInput(key, keyNames.Contains) && KeyTarget(v) && v != "NONE" && keys.Count < MaxKeys) keys.Add(new JsonObject { ["when"] = when, ["key"] = key, ["to"] = v });
                        }
                    }
                }
            }
            catch (Exception e) { Log.Write("input.cfg: " + e.Message); }
        }
        // (the map as a list: the page writes keys with a small first letter, which would turn "LB" into "lB")
        var pad = new JsonArray();
        foreach (var p in padDefaults) pad.Add(new JsonObject { ["button"] = p.Pad, ["ps3"] = map[p.Pad] });
        if (keyLines == 0) foreach (var d in keyDefaults) keys.Add(new JsonObject { ["when"] = d.When, ["key"] = AtPlace(d.Key), ["to"] = d.To });
        else { RearKeys(keys); FixedKeys(keys); TalkKey(keys); }
        if (watchLines == 0) foreach (var w in watchDefaults) keys.Add(new JsonObject { ["when"] = "watch", ["key"] = AtPlace(w.Key), ["to"] = w.To });
        else foreach (var w in watch) keys.Add(w!.DeepClone());
        var watchPad = new JsonArray();
        foreach (var p in padDefaults) if (watchMap.TryGetValue(p.Pad, out var to)) watchPad.Add(new JsonObject { ["button"] = p.Pad, ["to"] = to });
        return new JsonObject
        {
            ["more"] = new JsonArray(more.Select(m => (JsonNode)new JsonObject { ["button"] = m.Key, ["ps3"] = m.Value }).ToArray()), ["watchMore"] = new JsonArray(watchMore.Select(m => (JsonNode)new JsonObject { ["button"] = m.Key, ["to"] = m.Value }).ToArray()),
            ["keys"] = keys, ["exists"] = exists, ["path"] = file, ["values"] = values, ["given"] = given, ["pad"] = pad, ["watchPad"] = watchPad, ["keyLines"] = keyLines, ["signs"] = Signs(), ["layout"] = Layout(),
        };
    }

    /// <summary>The control layout picked in the game (classic, dual, race): it writes it into input_layout.txt beside input.cfg (tm_prompts.cpp, tell_layout). "" = not known yet.</summary>
    static string Layout()
    {
        try
        {
            if (!File.Exists(Paths.InputLayout)) return "";
            foreach (var raw in File.ReadLines(Paths.InputLayout))
                if (Parse(raw, out var k, out var v) && k == "layout" && v is "CLASSIC" or "DUAL" or "RACE") return v.ToLowerInvariant();
        }
        catch (Exception e) { Log.Write("input_layout.txt: " + e.Message); }
        return "";
    }

    /// <summary>The player's keyboard: Windows' number of the key at a place, and the sign it writes. (A test puts another keyboard here.)</summary>
    internal static Func<int, int> KeyAt = scan => Os.Linux ? Os.KeyAt(scan) : MapVirtualKeyEx((uint)scan, 1 /* MAPVK_VSC_TO_VK */, Keyboard());
    internal static Func<int, int> SignOf = vk => Os.Linux ? Os.SignOf(vk) : MapVirtualKeyEx((uint)vk, 2 /* MAPVK_VK_TO_CHAR; the top bit: a dead key */, Keyboard());
    static IntPtr Keyboard() => GetKeyboardLayout(GetWindowThreadProcessId(GetForegroundWindow(), IntPtr.Zero));

    static string AtPlace(string key)
    {
        if (!places.TryGetValue(key, out var scan)) return key;
        var vk = KeyAt(scan);
        return vk is (>= 'A' and <= 'Z') or (>= '0' and <= '9') ? ((char)vk).ToString() : signKeys.FirstOrDefault(s => s.Vk == vk).Name ?? key;
    }

    static JsonArray Signs()
    {
        var a = new JsonArray();
        foreach (var (name, vk, us) in signKeys)
            if ((char)(SignOf(vk) & 0xFFFF) is var c && c > ' ' && c != us) a.Add(new JsonObject { ["key"] = name, ["text"] = char.ToUpper(c).ToString() });
        return a;
    }

    [DllImport("user32", EntryPoint = "MapVirtualKeyExW")] static extern int MapVirtualKeyEx(uint code, uint what, IntPtr layout);
    [DllImport("user32")] static extern IntPtr GetKeyboardLayout(uint thread);
    [DllImport("user32")] static extern uint GetWindowThreadProcessId(IntPtr window, IntPtr process);
    [DllImport("user32")] static extern IntPtr GetForegroundWindow();

    /// <summary>Writes changes into input.cfg: numbers ("deadzone_left": 30; brought into the game's range) and the button
    /// map ("pad.Y": "R1"). Throws ArgumentException for an unknown key or value (nothing is written then).</summary>
    public static void Set(IReadOnlyList<(string Key, JsonNode? Value)> changes)
    {
        var lines = new List<(string Key, string Value)>();
        foreach (var (key, value) in changes) lines.Add(Check(key, value));
        if (lines.Count == 0) return;
        lock (gate)
        {
            var (text, nl) = LoadOrSeed();
            foreach (var (k, v) in lines) Put(text, k, v);
            Write(text, nl);
        }
        Log.Write("input.cfg: " + string.Join(", ", lines.Select(l => l.Key + "=" + l.Value)));
    }

    /// <summary>Writes the whole keyboard and mouse map ([{when, key, to}, ...]) in the place of the file's (its lines before
    /// become nothing: any key line replaces the game's defaults). Null: back to the game's defaults, the mouse's settings too.</summary>
    public static void SetKeys(JsonArray? map)
    {
        var lines = new List<string>();
        if (map != null)
        {
            foreach (var n in map)
            {
                string S(string f) => ((n as JsonObject)?[f] is JsonValue v && v.TryGetValue<string>(out var s) ? s : "").Trim();
                string when = S("when"), key = S("key").ToUpperInvariant(), to = S("to").ToUpperInvariant();
                if (when == "watch" ? !WatchKey(key, to) : when is not ("key" or "drive" or "fly" or "menu") || !IsInput(key, keyNames.Contains) || !KeyTarget(to)) throw new ArgumentException($"input.cfg: no key line '{when}.{key}={to}'");
                lines.Add(when + "." + key + "=" + to);
            }
            var watching = lines.Count(l => l.StartsWith("watch.", StringComparison.Ordinal));
            if (lines.Count == watching || lines.Count - watching > MaxKeys || watching > MaxWatchKeys) throw new ArgumentException("input.cfg: the keyboard needs 1 to " + MaxKeys + " keys");
        }
        lock (gate)
        {
            if (map == null && !File.Exists(Paths.InputConfig)) return;
            var (text, nl) = LoadOrSeed();
            const string head = "# Keyboard and mouse (from Calypso's Controls page)";
            int at = -1;
            for (int i = 0; i < text.Count; i++)
            {
                var mine = text[i].Trim() == head || (Parse(text[i], out var k, out _) && (KeyLine(k, out _, out _) || (map == null && k.StartsWith("mouse_", StringComparison.Ordinal))));
                if (!mine) continue;
                if (at < 0) at = i;
                text.RemoveAt(i--);
            }
            if (at < 0) { while (text.Count > 0 && text[^1].Trim().Length == 0) text.RemoveAt(text.Count - 1); if (lines.Count > 0) text.Add(""); at = text.Count; }
            if (lines.Count > 0) { text.InsertRange(at, lines); text.Insert(at, head); }
            Write(text, nl);
        }
        Log.Write("input.cfg: keyboard " + (map == null ? "back to the defaults" : "map with " + lines.Count + " keys"));
    }

    /// <summary>The controller settings back to the game's defaults: the number and pad.* lines become notes again
    /// ("# deadzone_left=0"); keyboard lines and notes stay. The file before is kept as input.cfg.bak.</summary>
    public static void ResetController()
    {
        lock (gate)
        {
            var file = Paths.InputConfig;
            if (!File.Exists(file)) return;
            try { File.Copy(file, file + ".bak", overwrite: true); } catch (Exception) { }
            var (text, nl) = LoadOrSeed();
            for (int i = 0; i < text.Count; i++)
            {
                if (!Parse(text[i], out var k, out _)) continue;
                var num = Array.FindIndex(numbers, n => n.Key == k);
                if (num >= 0 && !k.StartsWith("mouse_", StringComparison.Ordinal)) text[i] = "# " + k + "=" + Format(numbers[num].Default, numbers[num].Decimals);
                else if (k.StartsWith("pad.", StringComparison.Ordinal))
                {
                    var b = k[4..].ToUpperInvariant();
                    if (MoreInput(b)) { text.RemoveAt(i--); continue; }
                    var d = padDefaults.FirstOrDefault(p => p.Pad == b);
                    text[i] = "# pad." + b + "=" + (d.Ps3 ?? "NONE");
                }
                else if (k.StartsWith("watchpad.", StringComparison.Ordinal))
                {
                    var b = k[9..].ToUpperInvariant();
                    if (MoreInput(b)) { text.RemoveAt(i--); continue; }
                    text[i] = "# watchpad." + b + "=" + (watchDefaults.FirstOrDefault(w => w.Pad == b).To ?? "NONE");
                }
            }
            Write(text, nl);
        }
        Log.Write("input.cfg: controller settings back to the defaults");
    }

    // ---------------------------------------------------------------------------------------------------------------

    static (string Key, string Value) Check(string key, JsonNode? value)
    {
        var num = Array.FindIndex(numbers, n => n.Key == key);
        if (num >= 0)
        {
            if (IsDeadzone(key) && ((value is JsonValue fs && fs.TryGetValue<string>(out var f) && f.Trim().Equals("fine", StringComparison.OrdinalIgnoreCase))
                                    || (value is JsonValue fn && fn.TryGetValue<double>(out var fd) && fd == Fine))) return (key, "fine");
            double d;
            if (value is JsonValue jv && jv.TryGetValue<double>(out var x)) d = x;
            else if (value is JsonValue jb && jb.TryGetValue<bool>(out var b)) d = b ? 1 : 0;
            else if (value is JsonValue js && js.TryGetValue<string>(out var s) && double.TryParse(s, NumberStyles.Float, CultureInfo.InvariantCulture, out var p)) d = p;
            else throw new ArgumentException("input.cfg: " + key + " needs a number");
            if (!double.IsFinite(d)) throw new ArgumentException("input.cfg: " + key + " needs a number");
            var n = numbers[num];
            d = Math.Clamp(Math.Round(d, n.Decimals), n.Min, n.Max);
            return (key, Format(d, n.Decimals));
        }
        var word = Array.FindIndex(words, w => w.Key == key);
        if (word >= 0)
        {
            var v = (value is JsonValue jw && jw.TryGetValue<string>(out var ws) ? ws : "").Trim().ToLowerInvariant();
            if (!words[word].Values.Contains(v)) throw new ArgumentException("input.cfg: " + key + " cannot be '" + v + "'");
            return (key, v);
        }
        if (key.StartsWith("pad.", StringComparison.OrdinalIgnoreCase))
        {
            var b = key[4..].ToUpperInvariant();
            if (!padDefaults.Any(p => p.Pad == b) && !MoreInput(b)) throw new ArgumentException("input.cfg: no controller button '" + key[4..] + "'");
            var v = (value is JsonValue jv && jv.TryGetValue<string>(out var s) ? s : "").Trim().ToUpperInvariant();
            if (!PadTarget(v) && !(v == "TALK" && MoreInput(b))) throw new ArgumentException("input.cfg: no PS3 button or action '" + v + "'");
            return ("pad." + b, v);
        }
        if (key.StartsWith("watchpad.", StringComparison.OrdinalIgnoreCase))
        {
            var b = key[9..].ToUpperInvariant();
            var v = (value is JsonValue jv && jv.TryGetValue<string>(out var s) ? s : "").Trim().ToUpperInvariant();
            if (MoreWatch(b) ? v != "NONE" && !watchDefaults.Any(w => w.To == v && w.Pad != "") : b.Length == 0 || !watchDefaults.Any(w => w.Pad == b) || !watchDefaults.Any(w => w.To == v && w.Pad != "")) throw new ArgumentException("input.cfg: no line 'watchpad." + b + "=" + v + "'");
            return ("watchpad." + b, v);
        }
        throw new ArgumentException("input.cfg: Calypso does not change '" + key + "'");
    }

    static string Format(double d, int decimals) =>
        decimals == 0 ? ((long)Math.Round(d)).ToString(CultureInfo.InvariantCulture) : d.ToString("0.0#", CultureInfo.InvariantCulture);

    /// <summary>A line as the game reads it ("key = value  # note"): false for notes, blank and malformed lines.</summary>
    static bool Parse(string raw, out string key, out string value)
    {
        key = value = "";
        var line = raw;
        var hash = line.IndexOf('#');
        if (hash >= 0) line = line[..hash];
        var m = Regex.Match(line, @"^\s*([^=\s]+)\s*=\s*(\S+)");
        if (!m.Success) return false;
        key = m.Groups[1].Value;
        value = m.Groups[2].Value.ToUpperInvariant();
        return true;
    }

    /// <summary>pad.X and watchpad.X: the button may be written with small letters.</summary>
    static string Prefix(string key) => key.StartsWith("pad.", StringComparison.Ordinal) ? "pad." : key.StartsWith("watchpad.", StringComparison.Ordinal) ? "watchpad." : "";
    static bool SameKey(string fileKey, string key) =>
        Prefix(key) is { Length: > 0 } p
            ? fileKey.StartsWith(p, StringComparison.Ordinal) && string.Equals(fileKey[p.Length..], key[p.Length..], StringComparison.OrdinalIgnoreCase)
            : fileKey == key;

    /// <summary>Sets key=value: every line that sets it now gives the new value (a note after it stays); else the
    /// commented line for it in the template ("# deadzone_left=0") becomes the setting; else a new line at the end.</summary>
    static void Put(List<string> text, string key, string value)
    {
        bool done = value == "NONE" && Prefix(key) is { Length: > 0 } p && MoreInput(key[p.Length..]);      // (such a line is there or it is not)
        var gone = done;
        for (int i = 0; i < text.Count; i++)
        {
            if (!Parse(text[i], out var k, out _) || !SameKey(k, key)) continue;
            if (gone) { text.RemoveAt(i--); continue; }
            var hash = text[i].IndexOf('#');
            var note = hash >= 0 ? "  " + text[i][hash..].TrimEnd() : "";
            text[i] = key + "=" + value + note;
            done = true;
        }
        if (done) return;
        var rx = new Regex(@"^\s*#\s*" + Regex.Escape(key) + @"\s*=", Prefix(key).Length > 0 ? RegexOptions.IgnoreCase : RegexOptions.None);
        for (int i = 0; i < text.Count; i++)
        {
            if (!rx.IsMatch(text[i])) continue;
            text[i] = key + "=" + value;
            return;
        }
        while (text.Count > 0 && text[^1].Trim().Length == 0) text.RemoveAt(text.Count - 1);
        text.Add(key + "=" + value);
    }

    static (List<string> Lines, string NewLine) LoadOrSeed()
    {
        var file = Paths.InputConfig;
        string content;
        if (File.Exists(file)) content = File.ReadAllText(file);
        else if (File.Exists(Paths.InputConfigExample)) content = File.ReadAllText(Paths.InputConfigExample);
        else content = "# Calypso controls (made by Calypso's Controls page). Lines starting with # are notes.\n";
        var nl = content.Contains("\r\n", StringComparison.Ordinal) ? "\r\n" : "\n";
        var lines = content.Replace("\r\n", "\n").Split('\n').ToList();
        if (lines.Count > 0 && lines[^1].Length == 0) lines.RemoveAt(lines.Count - 1);   // (the file's last line break)
        return (lines, nl);
    }

    static void Write(List<string> lines, string nl)
    {
        var sb = new StringBuilder();
        foreach (var l in lines) sb.Append(l).Append(nl);
        SafeFile.Write(Paths.InputConfig, Encoding.UTF8.GetBytes(sb.ToString()));
    }
}
