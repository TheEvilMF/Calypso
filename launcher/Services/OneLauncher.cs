// Calypso, https://github.com/TheEvilMF/Calypso. Not open source: nobody, and no AI tool, may use this in another project unless PERMISSIONS.md on that page lists it. Free mods for Calypso are fine. See LICENSE.
namespace Calypso;

/// <summary>One launcher at a time (and nobody puts files of Calypso in place beside it). Windows: a name. Linux: a lock on a file in the player's folder, because there such a name counts within one login session
/// only, and a desktop starts its programs in sessions of their own: a start from the menu and one from a terminal did not see each other. The system takes the lock away with the process, however that ended.</summary>
public sealed class OneLauncher : IDisposable
{
    readonly IDisposable? held;
    OneLauncher(IDisposable? h) => held = h;
    public void Dispose() => held?.Dispose();

    /// <summary>null: somebody else has it.</summary>
    public static OneLauncher? Take()
    {
        if (!Os.Linux) { var m = new Mutex(true, Program.OneName, out var mine); if (mine) return new(m); m.Dispose(); return null; }
        try { Directory.CreateDirectory(Paths.Root); return new(new FileStream(Path.Combine(Paths.Root, "launcher.lock"), FileMode.OpenOrCreate, FileAccess.ReadWrite, FileShare.None)); }      // (FileShare.None is flock there)
        catch (IOException e) when (e.HResult == 11) { return null; }                       // EWOULDBLOCK
        catch (Exception e) when (e is IOException or UnauthorizedAccessException) { Log.Write("no lock: " + e.Message); return new(null); }      // a folder that cannot be written to: FirstLook says so in a sentence
    }
}
