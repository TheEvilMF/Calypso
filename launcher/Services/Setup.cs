// Calypso, https://github.com/TheEvilMF/Calypso. Not open source: nobody, and no AI tool, may use this in another project unless PERMISSIONS.md on that page lists it. Free mods for Calypso are fine. See LICENSE.
using System.Diagnostics;
using System.Text;

namespace Calypso;

/// <summary>The first-time setup (tools\setup.ps1): the official 1.06 update from Sony, the game's program decrypted and
/// translated, the build. Started from the setup page; one at a time; its output goes to runs\setup.log, which the page
/// shows as progress. Re-running it continues or repairs (every step checks what is already there).</summary>
public static class Setup
{
    static readonly object gate = new();
    static Process? proc;
    static int lastExit = int.MinValue;

    public static string Script => Path.Combine(Paths.Root, "tools", "setup.ps1");
    public static string LogFile => Path.Combine(Paths.Root, "runs", "setup.log");
    /// <summary>Written by setup.ps1 when everything is done.</summary>
    public static string DoneFile => Path.Combine(Paths.Root, "setup.json");

    public static bool Done => File.Exists(DoneFile);

    /// <summary>Starts the setup unless it runs already. Returns null, or why it cannot start.</summary>
    public static string? Start()
    {
        lock (gate)
        {
            if (proc != null && !proc.HasExited) return null;   // already running: the page just follows it
            if (!File.Exists(Script)) return "The setup script is missing: " + Script;
            Directory.CreateDirectory(Path.GetDirectoryName(LogFile)!);
            File.WriteAllText(LogFile, "");
            var psi = new ProcessStartInfo("powershell.exe",
                "-NoProfile -ExecutionPolicy Bypass -File \"" + Script + "\"")
            {
                WorkingDirectory = Paths.Root,
                UseShellExecute = false,
                CreateNoWindow = true,
                RedirectStandardOutput = true,
                RedirectStandardError = true,
                StandardOutputEncoding = Encoding.UTF8,
                StandardErrorEncoding = Encoding.UTF8,
            };
            var p = new Process { StartInfo = psi, EnableRaisingEvents = true };
            void Append(string? line)
            {
                if (line == null) return;
                lock (gate) { try { File.AppendAllText(LogFile, line + "\n"); } catch (IOException) { } }
            }
            p.OutputDataReceived += (_, e) => Append(e.Data);
            p.ErrorDataReceived += (_, e) => Append(e.Data);
            p.Exited += (_, _) => { lock (gate) lastExit = p.ExitCode; Log.Write("setup exited: " + p.ExitCode); };
            p.Start();
            p.BeginOutputReadLine();
            p.BeginErrorReadLine();
            proc = p;
            lastExit = int.MinValue;
            Log.Write("setup started: pid " + p.Id);
            return null;
        }
    }

    /// <summary>Where it stands: running, done, failed (with the last lines of its log).</summary>
    public static (bool Running, bool Done, bool Failed, string[] Tail) Status()
    {
        bool running;
        int exit;
        lock (gate) { running = proc != null && !proc.HasExited; exit = lastExit; }
        string[] tail = Array.Empty<string>();
        try
        {
            if (File.Exists(LogFile))
            {
                string text;
                using (var fs = new FileStream(LogFile, FileMode.Open, FileAccess.Read, FileShare.ReadWrite | FileShare.Delete))
                using (var sr = new StreamReader(fs, Encoding.UTF8)) text = sr.ReadToEnd();
                tail = text.Split('\n', StringSplitOptions.RemoveEmptyEntries).Select(l => l.TrimEnd('\r')).TakeLast(12).ToArray();
            }
        }
        catch (IOException) { }
        return (running, Done && !running, !running && exit != int.MinValue && exit != 0, tail);
    }
}
