// Calypso, https://github.com/TheEvilMF/Calypso. Not open source: nobody, and no AI tool, may use this in another project unless PERMISSIONS.md on that page lists it. Free mods for Calypso are fine. See LICENSE.
using System.Globalization;

namespace Calypso;

/// <summary>
/// What the Paint Shop page fetches from https://disc.calypso/, made from the player's own files at the moment it is asked for:
///   /car/{name}.cvm              a whole car as one file (CarMesh.cs)
///   /rtt/{folder}/{file}.rtt     a factory paint picture: cars\{folder}\{file}.rtt, for the new cars out of newcars\
///   /level/{name}.rtt            the surroundings of a level, the picture the game itself mirrors in its cars: globals\rt\textures\reflectionmaps\{name}_r.rtt
///   /level/{name}.ltn            the light of that level (sun, sky, colours): levels\{name}.ltn, readable text
///   /thumb/{name}.jpg            the small picture of a car the page has made (designs\pictures)
///   /designs/{id}.calypsopaint   one of the player's designs; .jpg its picture, .undo its steps; of one out of the Showcase .jpg and .cdz (the paint, only to be looked at)
///   /designs/sheet/{token}       the picture that was picked and is watched since (PaintDialogs.cs)
/// Called by AssetServer (a broken file throws; it reports that and answers 404). Any thread.
/// </summary>
public static class PaintFiles
{
    public sealed record Car(string Name, int Type, string Title, bool IsNew = false);

    /// <summary>The cars that can be painted, in the order of the page's strip: name on the page, number in the game, the driver's or car's own name.</summary>
    public static readonly IReadOnlyList<Car> Cars = new Car[]
    {
        new("sweet", 905, "Sweet Tooth"), new("dtooth", 929, "Dark Tooth", true), new("pizzaboy", 930, "Pizza Boy", true), new("spectre", 931, "Spectre", true), new("thumper", 932, "Thumper", true), new("wwidow", 933, "White Widow", true),
        new("minion", 928, "Minion", true), new("mrslam", 906, "Mr. Slam", true), new("dragula", 916, "Dragula", true), new("crazy8", 925, "Crazy 8", true), new("yellowjacket", 926, "Yellow Jacket", true), new("twister", 927, "Twister", true),
        new("crimson", 901, "Crimson Fury"), new("bullet", 902, "Reaper"), new("muscle", 910, "Death Warrant"), new("hearse", 919, "Shadow"), new("classic", 914, "Roadkill"),
        new("ambu", 917, "Meat Wagon"), new("suv", 912, "Outlaw"), new("esport", 915, "Kamikaze"), new("axel", 921, "Axel"), new("darkside", 900, "Darkside"), new("semi", 909, "Juggernaut"),
        new("towtruck", 908, "Junkyard Dog"), new("roadboat", 913, "Road Boat"), new("heli", 924, "Talon"), new("commvan", 918, "Vermin"), new("tankcar", 904, "Warthog"),
    };

    public static Car? Named(string? name) => Cars.FirstOrDefault(c => c.Name == name);

    /// <summary>Are the car's files on this PC? The disc's cars: with the disc. A new one: when its part of newcars\ is whole.</summary>
    public static bool There(Car car) => car.IsNew ? NewCarIsWhole(car.Name) : Paths.DiscRoot is { } disc && File.Exists(Os.Find(Path.Combine(disc, "USRDIR", "cars", car.Name + ".psarc")));

    /// <param name="path">the unescaped path of the address, "/car/crimson.cvm"</param>
    /// <param name="discRoot">the PS3_GAME folder (Paths.DiscRoot)</param>
    public static bool TryServe(string path, string discRoot, out byte[] body, out string mime)
    {
        body = Array.Empty<byte>(); mime = "application/octet-stream";
        var p = path.Split('/', StringSplitOptions.RemoveEmptyEntries);
        if (p.Length is < 2 or > 3) return false;
        string kind = p[0], file = p[^1], ext = Path.GetExtension(file), name = Path.GetFileNameWithoutExtension(file);
        if (name + ext != file || !Safe(name) || (p.Length == 3 && !Safe(p[1]))) return false;      // names only, never a way into another folder

        string usr = Path.Combine(discRoot, "USRDIR"), update = Path.GetFullPath(Path.Combine(discRoot, "..", "game", "BCUS98106", "USRDIR"));
        string? found = null;
        switch (kind, p.Length, ext)
        {
            case ("car", 2, ".cvm"):
                if (Named(name) is not { } car || !There(car)) return false;
                body = CarMesh.Export(usr, Directory.Exists(update) ? update : null, Paths.NewCarsDir, name);
                return true;
            case ("rtt", 3, ".rtt"):
                if (CarMesh.NewCars.TryGetValue(p[1], out var own)) found = Paths.NewCarsDir is { } n ? Path.Combine(n, own.File, "cars", own.File, file) : null;
                else if (CarMesh.Cars.Values.Any(c => c.Folder == p[1])) found = Disc(Path.Combine("cars", p[1], file));
                break;
            case ("level", 2, ".rtt"): found = Disc(Path.Combine("globals", "rt", "textures", "reflectionmaps", name + "_r.rtt")); break;
            case ("level", 2, ".ltn"): found = Disc(Path.Combine("levels", file)); mime = "text/plain"; break;
            case ("thumb", 2, ".jpg"):
                if (Named(name) == null) return false;
                found = PaintStore.PictureOf(name); mime = "image/jpeg"; break;
            case ("designs", 2, ".calypsopaint" or ".undo" or ".jpg" or ".cdz"):
                if (PaintStore.TryRead(name, ext, out body)) { if (ext == ".jpg") mime = "image/jpeg"; return true; }
                return false;
            case ("designs", 3, "") when p[1] == "sheet": return PaintDialogs.TryReadSheet(name, out body);
        }
        if (found == null || !File.Exists(found)) return false;
        body = File.ReadAllBytes(found);
        return true;

        string Disc(string rel) => Os.Find(Path.Combine(update, rel)) is var u && File.Exists(u) ? u : Os.Find(Path.Combine(usr, rel));
    }

    static bool Safe(string s)
    {
        if (s.Length is 0 or > 64) return false;
        foreach (char c in s) if (!(char.IsAsciiLetterOrDigit(c) || c is '_' or '-')) return false;
        return true;
    }

    // ---------------- the new cars ----------------
    static string said = "";

    /// <summary>The test the game makes (tm_newcars.cpp): newcars.stamp, written last by the setup, lists every file with its length. One missing or of another length = no such car, in the game and here.
    /// (The game also compares the number of the set with its own; the launcher does not know that one.)</summary>
    static bool NewCarIsWhole(string name)
    {
        if (Paths.NewCarsDir is not { } dir) return false;
        string file = CarMesh.NewCars[name].File, why = Missing(dir, file);
        if (why.Length > 0 && why != said) Log.Write("newcars: " + (said = why));
        return why.Length == 0;
    }

    /// <summary>What is wrong with a new car's files, "" = nothing.</summary>
    static string Missing(string dir, string car)
    {
        string[] lines;
        try { lines = File.ReadAllText(Path.Combine(dir, "newcars.stamp")).Split('\n', StringSplitOptions.RemoveEmptyEntries | StringSplitOptions.TrimEntries); }
        catch (Exception e) when (e is IOException or UnauthorizedAccessException) { return e.Message; }
        int end = Array.FindIndex(lines, l => l.StartsWith("END ", StringComparison.Ordinal)), models = 0;
        if (end < 1 || !lines[0].StartsWith("CALYPSO NEW CARS 1 ", StringComparison.Ordinal) || lines[end] != "END " + (end - 1).ToString(CultureInfo.InvariantCulture)) return "the list of the files is not whole";
        foreach (var l in lines[1..end])
        {
            var w = l.Split(' ', 5);      // <car> <length> <..> <..> <path under USRDIR>
            if (w.Length < 5 || !long.TryParse(w[1], NumberStyles.None, CultureInfo.InvariantCulture, out var length) || w[4].Contains("..") || w[4].Contains(':')) return "a line of the list is not good: " + l;
            if (w[0] != car) continue;
            var f = new FileInfo(Path.Combine(dir, car, Os.Native(w[4])));
            if (!f.Exists || f.Length != length) return car + " is left out, not whole: " + w[4];
            if (w[4] == "cars/" + car + ".psarc" || w[4] == "rcars/" + car + ".psarc") models++;
        }
        return models == 2 ? "" : car + " is left out: a model is missing";
    }
}
