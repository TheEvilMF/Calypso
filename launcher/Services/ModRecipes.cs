// Calypso, https://github.com/TheEvilMF/Calypso. Not open source: nobody, and no AI tool, may use this in another project unless PERMISSIONS.md on that page lists it. Free mods for Calypso are fine. See LICENSE.
namespace Calypso;

/// <summary>What the rules by layout (ModPack.cs) cannot see of a mod that brings its own program, by its number at GameBanana. A mod without a row works by the rules alone. Only what stands here can be said about one, and it counts for its later files, too (which Calypso a file is made for is asked of the file: ModMade.cs):
/// a file of the package to start, never a command line. Nothing of a mod is changed by us: it is laid down as its maker packed it (ModHouse.cs) and started as he meant it (ModProgram.cs).</summary>
public static class ModRecipes
{
    /// <summary>File 0: every file of that mod. Play: the file to start, when the rule would take another. Buttons: further programs of it that the player may start, each with the word on its button (Needs: what has to lie in mods\ before).
    /// Keep: what stays at an update of the mod, below its house (what lies in cache/ only when the new file is for the same Calypso). OwnSave: it plays with a save of its own. Shaders: it uses the shaders that are made here already. Log: what its program part writes at every
    /// start, below its house: not there afterwards, that part did not run. How: where in the game it is, or what to do first, in our own words (the maker's text is written for those who put it in by hand, and often says the opposite). First: the button to press
    /// first, until that file lies below its house. Linux: somebody has seen it work there. Blocked: why it is not to be had.</summary>
    public sealed record Recipe(int Mod, int File = 0)
    {
        public string Play { get; init; } = ""; public (string Label, string File)[] Buttons { get; init; } = []; public string Needs { get; init; } = ""; public string[] Keep { get; init; } = [];
        public bool OwnSave { get; init; } public bool Shaders { get; init; } public string Log { get; init; } = ""; public string How { get; init; } = ""; public (string Label, string Until) First { get; init; } = ("", ""); public bool Linux { get; init; } public string Blocked { get; init; } = "";
    }

    const string Garage = "In the game: One Player, Challenge, Accept. ";
    static readonly Recipe[] table =
    [
        // Brimstone's Tournament Mode (its README: made with 1.1.5)
        new(764790) { Keep = ["mods/Tournament Mode/progress.txt"], Shaders = true, Log = "tournament-log.txt", How = "In the game: One Player, last row: Tournament." },
        // Balancing Tweaks. Its window writes options.json when the player saves there, and needs the list the game writes in its first match
        new(763403) { Keep = ["mods/Balancing Tweaks/options.json", "mods/Balancing Tweaks/balance.csv"], Needs = "balance_names.csv", Shaders = true, Log = "balancing-log.txt", How = "Press Settings first and save there. Then Play.", First = ("Settings", "mods/Balancing Tweaks/options.json") },
        // PSX Sweet Tooth
        new(764893) { Shaders = true, How = Garage + "He is once left of Death Warrant." },
        // Hammerhead
        new(764943) { OwnSave = true, Keep = ["mods/Hammerhead/data"], Buttons = [("Face", "mods/Hammerhead/Face Hammerhead.cmd")], How = Garage + "It is once left of Death Warrant. Face: it drives against you, keep one bot on." },
        // SPE Paper Coupe
        new(765867) { OwnSave = true, Keep = ["SPEProfile", "cache/SPE117"], How = Garage + "It is once left of Death Warrant." },
        // TM4 Car Pack
        new(765073) { OwnSave = true, Keep = ["TM4CarsProfile", "cache/TM4Cars117"], How = Garage + "Its cars are the first ones left of Death Warrant." },
        // TM3 Car Pack
        new(765126) { OwnSave = true, Keep = ["TM3CarsProfile", "cache/TM3Cars117"], How = Garage + "Its cars are the first ones left of Death Warrant." },
    ];
    /// <summary>Is there one of them for Linux?</summary>
    public static bool Linux => table.Any(r => r.Linux);
    public static Recipe Of(int mod, int file) => table.FirstOrDefault(r => r.Mod == mod && r.File == file) ?? table.FirstOrDefault(r => r.Mod == mod && r.File == 0) ?? new(mod);
}
