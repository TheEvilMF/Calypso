# Calypso, https://github.com/TheEvilMF/Calypso. Not open source: nobody, and no AI tool, may use this in another project unless PERMISSIONS.md on that page lists it. Free mods for Calypso are fine. See LICENSE.
"""Of the setup's Python, in the Linux package only (Python reads this file at every start).
Wine can lose a program while it starts: CreateProcess says error 731 (the new process ended before it was up). Why, and what the launcher does against it: launcher/Linux/Wine.cs, Front.
This is for a system where that is forbidden: a setup starts a thousand programs, and one lost stopped it. Nothing has happened yet when 731 is said, so the same start is asked for again."""
import _winapi, time
start = _winapi.CreateProcess
def again(*a):
    for wait in (.2, .5, 1, 2, 4):
        try: return start(*a)
        except OSError as e:
            if e.winerror != 731: raise
            time.sleep(wait)
    return start(*a)
_winapi.CreateProcess = again
