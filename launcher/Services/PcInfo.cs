// Calypso, https://github.com/TheEvilMF/Calypso. Not open source: nobody, and no AI tool, may use this in another project unless PERMISSIONS.md on that page lists it. Free mods for Calypso are fine. See LICENSE.
using System.Diagnostics;
using System.Globalization;
using System.Text;
using System.Text.Json.Nodes;

namespace Calypso;

/// <summary>What calypso_pc.exe says about this PC: its screens, its graphics card and the picture's presets. Their table is in
/// twistedmetal\src\tm_presets.h, once, for the game's own page and for this launcher.</summary>
public static class PcInfo
{
    /// <summary>Asks for one screen (by its id, "" = by the older "monitor" number: 0 = the main one):
    /// {screens:[{id,name,main,x,y,w,h,hz,rates}], card:{name,memory,shared}, sets:[{id,scale,aniso,ao,mblur}], best:id}. Null when the program is missing or gives no such answer in ten seconds.</summary>
    public static JsonObject? Ask(string screen, int monitor)
    {
        var tool = Paths.PcTool;
        if (!File.Exists(tool)) return null;
        var all = GameLauncher.Displays();
        var at = monitor > 0 && monitor <= all.Count ? all[monitor - 1] : all.FirstOrDefault(d => d.Primary);
        try
        {
            var psi = Os.Program(tool); psi.UseShellExecute = false; psi.CreateNoWindow = psi.RedirectStandardOutput = true; psi.StandardOutputEncoding = Encoding.UTF8;
            psi.ArgumentList.Add("describe");
            if (screen.Length > 0) psi.ArgumentList.Add(screen);
            else if (at != null) psi.ArgumentList.Add(string.Create(CultureInfo.InvariantCulture, $"{at.Width}x{at.Height}"));
            using var p = Process.Start(psi)!;
            var text = p.StandardOutput.ReadToEndAsync();
            if (!text.Wait(10000)) { p.Kill(); Log.Write("calypso_pc.exe does not answer"); return null; }
            return JsonNode.Parse(text.Result) as JsonObject;
        }
        catch (Exception e) { Log.Write("calypso_pc.exe: " + e.Message); return null; }
    }

    /// <summary>The id of the n-th display Windows lists; null when the answer does not know it.</summary>
    public static string? ScreenId(JsonObject pc, int monitor)
    {
        var at = GameLauncher.Displays().FirstOrDefault(d => d.Index == monitor);
        return at == null ? null : (string?)(pc["screens"] as JsonArray)?.OfType<JsonObject>().FirstOrDefault(s => (int?)s["x"] == at.X && (int?)s["y"] == at.Y)?["id"];
    }

    /// <summary>The settings of the best preset in an answer.</summary>
    public static JsonObject BestSet(JsonObject pc)
    {
        var best = new JsonObject();
        foreach (var set in pc["sets"] as JsonArray ?? new JsonArray())
            if (set is JsonObject o && (string?)o["id"] == (string?)pc["best"])
                foreach (var kv in o) if (kv.Key != "id") best[kv.Key] = kv.Value?.DeepClone();
        return best;
    }
}
