// Calypso, https://github.com/TheEvilMF/Calypso. Not open source: nobody, and no AI tool, may use this in another project unless PERMISSIONS.md on that page lists it. Free mods for Calypso are fine. See LICENSE.
namespace Calypso;

/// <summary>Writes a file whole or not at all: beside it first and down to the disc, then in its place. A power cut or a
/// full disc in the middle leaves the old file as it was.</summary>
public static class SafeFile
{
    public static void Write(string path, byte[] bytes) { Put(path, bytes); ModProgram.Wrote(path); }
    public static void Put(string path, byte[] bytes)
    {
        var tmp = path + ".tmp";
        try
        {
            using (var f = new FileStream(tmp, FileMode.Create, FileAccess.Write, FileShare.None))
            {
                f.Write(bytes);
                f.Flush(flushToDisk: true);
            }
            for (int i = 0; ; i++)
                try { File.Move(tmp, path, overwrite: true); return; }
                catch (Exception e) when (i < 4 && e is IOException or UnauthorizedAccessException) { Thread.Sleep(30); }   // a virus scanner has it for a moment
        }
        catch (Exception)
        {
            try { File.Delete(tmp); } catch (Exception) { }
            throw;
        }
    }
}
