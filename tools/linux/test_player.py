# Calypso, https://github.com/TheEvilMF/Calypso. Not open source: nobody, and no AI tool, may use this in another project unless PERMISSIONS.md on that page lists it. Free mods for Calypso are fine. See LICENSE.
"""A stand-in for a music player on the desktop's bus (MPRIS), for test_music.py and for tests of the game by hand. No sound, no Spotify.   python3 -I test_player.py <name on the bus> <log> [Identity] [DesktopEntry]
It is told what to do by lines on its input:  song <title>|<artist>|<address of its picture>    play    pause    deaf (its volume cannot be changed)    hang <seconds>    quit      What is asked of it stands in the log."""
import sys, threading, time
import dbus, dbus.service
from dbus.mainloop.glib import DBusGMainLoop
from gi.repository import GLib
NAME, LOG = sys.argv[1:3]; WHO = sys.argv[3] if len(sys.argv) > 3 else NAME; ENTRY = sys.argv[4] if len(sys.argv) > 4 else ''
ROOT, PLAYER, PROPS = 'org.mpris.MediaPlayer2', 'org.mpris.MediaPlayer2.Player', 'org.freedesktop.DBus.Properties'
SONGS = [('First Song', 'The Stand-Ins', ''), ('Second Song', 'The Stand-Ins', ''), ('Third Song', 'Somebody Else', '')]
DBusGMainLoop(set_as_default=True)
def log(s): open(LOG, 'a').write('%.3f %s\n' % (time.time(), s))
class Player(dbus.service.Object):
    def __init__(self, bus): self.at, self.on, self.vol, self.deaf, self.extra = 0, False, 0.8, False, None; super().__init__(dbus.service.BusName(ROOT + '.' + NAME, bus), '/org/mpris/MediaPlayer2')
    def song(self): return self.extra or SONGS[self.at % 3]
    def meta(self):
        t, a, p = self.song(); d = {'mpris:trackid': dbus.ObjectPath('/song/%d' % self.at), 'mpris:length': dbus.Int64(180000000), 'xesam:title': t, 'xesam:artist': dbus.Array([a], 's'), 'xesam:userRating': 0.5, 'xesam:trackNumber': dbus.Int32(3)}
        if p: d['mpris:artUrl'] = p
        return dbus.Dictionary(d, 'sv')
    @dbus.service.method(PROPS, 's', 'a{sv}')
    def GetAll(self, face):
        if face == ROOT: return {'Identity': WHO, 'CanQuit': False, 'SupportedUriSchemes': dbus.Array(['spotify'], 's'), **({'DesktopEntry': ENTRY} if ENTRY else {})}
        return {'PlaybackStatus': 'Playing' if self.on else 'Paused', 'Metadata': self.meta(), 'Volume': self.vol, 'CanPlay': True, 'CanPause': True, 'CanGoNext': True, 'Position': dbus.Int64(5)}
    @dbus.service.method(PROPS, 'ss', 'v')
    def Get(self, face, what): return self.GetAll(face)[what]
    @dbus.service.method(PROPS, 'ssv')
    def Set(self, face, what, v):
        log('Set %s %.3f' % (what, v))
        if what == 'Volume' and not self.deaf: self.vol = float(v)
    @dbus.service.method(PLAYER)
    def Play(self): log('Play'); self.on = True
    @dbus.service.method(PLAYER)
    def Pause(self): log('Pause'); self.on = False
    @dbus.service.method(PLAYER)
    def PlayPause(self): log('PlayPause'); self.on = not self.on
    @dbus.service.method(PLAYER)
    def Next(self): log('Next'); self.extra = None; self.at += 1
    @dbus.service.method(PLAYER)
    def Previous(self): log('Previous'); self.extra = None; self.at -= 1
    @dbus.service.method(PLAYER, 's')
    def OpenUri(self, u): log('OpenUri ' + u); self.extra = ('From the list', 'The Stand-Ins', ''); self.on = True
p = Player(dbus.SessionBus()); loop = GLib.MainLoop()
def told(l):
    c, _, v = l.rstrip('\n').partition(' ')
    if c == 'song': p.extra = tuple(v.replace('\\n', '\n').replace('\\t', '\t').split('|'))
    elif c == 'play': p.on = True
    elif c == 'pause': p.on = False
    elif c == 'deaf': p.deaf = True
    elif c == 'hang': time.sleep(float(v))
    elif c == 'quit': loop.quit()
def read():
    for l in sys.stdin: GLib.idle_add(told, l)
threading.Thread(target=read, daemon=True).start(); log('there'); loop.run()
