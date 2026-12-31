// Calypso, https://github.com/TheEvilMF/Calypso. Not open source: nobody, and no AI tool, may use this in another project unless PERMISSIONS.md on that page lists it. Free mods for Calypso are fine. See LICENSE.
using System;
using System.Collections.Generic;
using System.IO;
using System.Linq;
using System.Threading;
using System.Threading.Tasks;
using System.Windows;
using System.Windows.Controls;
using System.Windows.Documents;
using System.Windows.Input;
using System.Windows.Interop;
using System.Windows.Markup;
using System.Windows.Media;
using System.Windows.Media.Imaging;
using System.Windows.Shapes;

namespace CalypsoSetup
{
    /// <summary>The one page of the setup, by what it has to say: ask, work, done, trouble; the uninstaller: ask, sure, work, gone, trouble.</summary>
    public sealed class Page
    {
        public readonly Grid Root; public Func<IntPtr> Owner = () => IntPtr.Zero; public Action Close = () => { };
        readonly Package p; readonly bool remove; string dir; CancellationTokenSource stop; Action enter, esc; bool busy; double at; readonly Dictionary<string, long> weights = new Dictionary<string, long>();
        T Get<T>(string n) where T : class { return (T)Root.FindName(n); }
        TextBlock Txt(string n) { return Get<TextBlock>(n); }
        static BitmapImage Picture(string n) { var b = new BitmapImage(); b.BeginInit(); b.CacheOption = BitmapCacheOption.OnLoad; b.StreamSource = App.Part(n); b.EndInit(); b.Freeze(); return b; }

        public Page(Package p, bool remove, string dir)
        {
            this.p = p; this.remove = remove; this.dir = dir; Root = (Grid)XamlReader.Load(App.Part("Window.xaml"));
            Get<Image>("Hero").Source = Picture("hero.png"); Get<Image>("Face").Source = Picture("face.png"); Get<Image>("Word").Source = Picture("word.png");
            Get<Button>("Go").Click += (_, e) => { if (enter != null) enter(); }; Get<Button>("No").Click += (_, e) => { if (esc != null) esc(); }; Get<Button>("Change").Click += (_, e) => Change();
        }
        public bool Busy { get { return busy; } }
        /// <summary>Tests only (--hidden): what stands there, and its red button pressed.</summary>
        public void Press() { var g = Get<Button>("Go"); if (busy || g.Visibility != Visibility.Visible || !g.IsEnabled) return; Log.Write("page: " + Txt("Head").Text + " [" + g.Content + "]"); g.IsEnabled = false; g.RaiseEvent(new RoutedEventArgs(System.Windows.Controls.Primitives.ButtonBase.ClickEvent)); }
        public void Esc() { if (esc != null) esc(); }

        void Show(string eye, string head, string lead, string parts, string go, Action enter, string no, Action esc)
        {
            Txt("Eye").Text = eye.ToUpperInvariant(); var h = Txt("Head"); h.Text = head.ToUpperInvariant(); h.FontSize = head.Length > 34 ? 38 : head.Length > 20 ? 44 : 50; h.LineHeight = h.FontSize; Txt("Lead").Text = lead.Replace(":\\", ":\u2060\\\u2060");      // (no new line inside C:\)
            foreach (var x in new[] { "Where", "Busy", "Ticks" }) Get<StackPanel>(x).Visibility = parts == x ? Visibility.Visible : Visibility.Collapsed;
            this.enter = enter; this.esc = esc; var g = Get<Button>("Go"); var n = Get<Button>("No"); g.Visibility = go == null ? Visibility.Collapsed : Visibility.Visible; n.Visibility = no == null ? Visibility.Collapsed : Visibility.Visible; n.Margin = new Thickness(go == null ? 0 : 16, 0, 0, 0);
            g.Content = (go ?? "").ToUpperInvariant(); n.Content = (no ?? "").ToUpperInvariant(); g.IsEnabled = true; if (go != null) g.Focus(); else if (no != null) n.Focus();
        }

        // ---------------- in ----------------
        public void Ask()
        {
            if (remove) { AskAway(); return; }
            var have = Place.Have(dir); var again = have == p.Version; var made = Place.Text(System.IO.Path.Combine(dir, "setup.json"), "id"); var anew = have != null && !string.IsNullOrEmpty(made) && made != p.Id;
            var keeps = " Your saves, settings, paint jobs, mods and your game stay as they are.";
            Show("Version " + p.Version, have == null ? "Install Calypso" : again ? "Put Calypso right" : "Renew Calypso",
                have == null ? "Twisted Metal (2012) on your PC, made from your own disc. First the program goes into a folder; Calypso itself then asks for the disc." :
                again ? "Calypso " + p.Version + " is here already. What is missing or damaged of it is put back." + keeps :
                "Calypso " + have + " is here and becomes " + p.Version + "." + (anew ? " Your saves, settings, paint jobs and mods stay as they are. Your game is prepared once more afterwards: 10 to 40 minutes, without your disc." : keeps),
                "Where", have == null ? "Install" : again ? "Put it right" : "Renew", Work, null, () => Close());
            Txt("Dir").Text = dir; Txt("Dir").ToolTip = dir; var room = Txt("Room"); room.Inlines.Clear();
            try
            {
                long need = Place.Needs(p, dir) + Place.Spare, free = Place.Free(dir); var drive = System.IO.Path.GetPathRoot(dir).TrimEnd('\\'); var line = have == null ? "Calypso needs " + Place.Size(need) + " here. The game will need 16 GB more, and Evil HD 11 GB while it is made (9 GB in the end)." : "It needs " + Place.Size(need) + " for it.";
                room.Inlines.Add(new Run(line + " ")); var f = new Run("Free on " + drive + " " + Place.Size(free) + "."); if (free < need + (have == null ? 16000000000 : 0)) { f.Foreground = new SolidColorBrush(Color.FromRgb(0xff, 0x9a, 0x7c)); f.FontWeight = FontWeights.Bold; if (free >= need) f.Text = "Free on " + drive + " " + Place.Size(free) + ": enough for Calypso, not for the game."; }
                room.Inlines.Add(f);
            }
            catch (Exception) { }
        }
        void Change() { try { var d = Win.Folder(Owner(), dir); if (d != null) { dir = Place.Chosen(d); Ask(); } } catch (Exception e) { Log.Write("folder: " + e.Message); } }
        void Work()
        {
            busy = true; stop = new CancellationTokenSource(); var token = stop.Token; Working(Place.Have(dir) == null ? "Installing Calypso" : "Renewing Calypso", "Stop", () => { stop.Cancel(); Get<Button>("No").IsEnabled = false; });
            Task.Run(() => Install.Run(p, dir, Say, token)).ContinueWith(t =>
            {
                busy = false; Get<Button>("No").IsEnabled = true; var e = t.IsFaulted ? t.Exception.InnerException : null;
                if (t.IsCanceled || e is OperationCanceledException) Ask(); else if (e != null) Trouble(e); else Done();
            }, TaskScheduler.FromCurrentSynchronizationContext());
        }
        void Working(string head, string no, Action esc) { at = 0; Show(remove ? "Calypso" : "Version " + p.Version, head, dir, "Busy", null, null, no, esc); Bar(0, ""); }
        int shown = -1;
        void Say(double x, string what)
        {
            if (what == null && (int)(x * 300) == shown) return; shown = (int)(x * 300);
            Root.Dispatcher.BeginInvoke(new Action(() => { Bar(x, what); if (x >= .94 && !remove) Get<Button>("No").Visibility = Visibility.Hidden; }));      // (from here on it takes a second, and is not stopped in the middle)
        }
        void Bar(double x, string what) { at = Math.Max(at, x); Get<Rectangle>("Bar").Width = 600 * at; Txt("Pct").Text = (int)(at * 100) + " %"; if (what != null) Txt("Doing").Text = what; }
        void Done()
        {
            Show("Version " + p.Version, "Calypso is ready", "It opens now. You find it on the desktop and in the Start menu under " + App.Name + ".", "", "Open Calypso", Open, null, () => Close());
            if (!App.Test) Root.Dispatcher.BeginInvoke(new Action(Open), System.Windows.Threading.DispatcherPriority.ApplicationIdle);
        }
        void Open() { if (App.Start(dir)) { var t = new System.Windows.Threading.DispatcherTimer { Interval = TimeSpan.FromSeconds(1.5) }; t.Tick += (_, e) => { t.Stop(); Close(); }; t.Start(); } else Trouble(new Trouble("Calypso does not open", "It is in place, but Windows did not let it start. A virus scanner may be in the way. Open it with its icon on the desktop.")); }

        public void Trouble(Exception e)
        {
            var t = e as Trouble ?? new Trouble("It did not work", "Windows says: " + e.Message); if (!(e is Trouble)) Log.Write(e.ToString()); Log.Write("TROUBLE " + t.Head + ": " + t.Message); var lost = p == null;
            Show(p == null || remove ? "Calypso" : "Version " + p.Version, t.Head, t.Message, "", lost ? "Close" : "Back", lost ? Close : new Action(Ask), lost ? null : "Close", () => Close());
        }

        // ---------------- out ----------------
        static readonly string[] kinds = { "saves", "designs", "own", "game" };
        IEnumerable<string> Names(string k) { return k == "saves" ? Place.Saves : k == "designs" ? Place.Designs : k == "own" ? Place.OwnIn(dir) : Place.Game; }
        static string Word(string k) { return k == "saves" ? "Your saves and trophies" : k == "designs" ? "Your paint jobs" : k == "own" ? "Your settings and mods" : "The game Calypso made from your disc, and Evil HD"; }
        void AskAway()
        {
            try { Uninstall.Look(dir); } catch (Trouble t) { Show("Calypso", t.Head, t.Message, "", "Try again", AskAway, "Close", () => Close()); return; }
            Show("Calypso " + Place.Have(dir), "Remove Calypso?", "The program goes. What is yours stays in the folder, unless you tick it here:", "Ticks", "Remove", () => { if (Ticked().Any()) Sure(); else Away(); }, "Cancel", () => Close());
            foreach (var k in kinds)
            {
                if (!weights.ContainsKey(k)) weights[k] = Names(k).Sum(n => Place.Weight(System.IO.Path.Combine(dir, n))); var b = Get<CheckBox>("T_" + k); b.Visibility = weights[k] > 0 ? Visibility.Visible : Visibility.Collapsed;
                var line = new TextBlock(new Run(Word(k))); line.Inlines.Add(new Run("   " + Place.Size(weights[k])) { Foreground = new SolidColorBrush(Color.FromRgb(0xa9, 0x9e, 0x93)), FontSize = 16 }); b.Content = line;
            }
            if (weights.Values.All(w => w == 0)) Txt("Lead").Text = "The program goes. There is nothing of yours in its folder.";
        }
        List<string> Ticked() { return kinds.Where(k => Get<CheckBox>("T_" + k).IsChecked == true && weights[k] > 0).ToList(); }
        void Sure()
        {
            var t = Ticked().Select(k => Word(k)).Select(w => char.ToLowerInvariant(w[0]) + w.Substring(1)).ToList();
            Show("Calypso", "Are you sure?", "This goes for good: " + string.Join("; ", t) + ".", "", "Remove for good", Away, "Back", AskAway);
        }
        void Away()
        {
            busy = true; var with = Ticked(); Working("Removing Calypso", null, null);
            Task.Run(() => Uninstall.Run(dir, with, Say)).ContinueWith(t =>
            {
                busy = false; if (t.IsFaulted) { var e = t.Exception.InnerException; var x = e as Trouble ?? new Trouble("It did not work", "Windows says: " + e.Message); Show("Calypso", x.Head, x.Message, "", "Close", () => Close(), null, () => Close()); return; }
                Gone();
            }, TaskScheduler.FromCurrentSynchronizationContext());
        }
        void Gone() { Show("Calypso", "Calypso is gone", Directory.Exists(dir) ? "What is yours is still in \u201c" + dir + "\u201d. Install Calypso into the same folder again and it is all there." : "Nothing of it is left on this PC.", "", "Close", () => Close(), null, () => Close()); }

        // ---------------- pictures of it, for tests ----------------
        void Draw(string file)
        {
            Root.Measure(new Size(900, 560)); Root.Arrange(new Rect(0, 0, 900, 560)); Root.UpdateLayout(); var b = new RenderTargetBitmap(1350, 840, 144, 144, PixelFormats.Pbgra32); b.Render(Root);
            var e = new PngBitmapEncoder(); e.Frames.Add(BitmapFrame.Create(b)); using (var f = File.Create(file)) e.Save(f);
        }
        public void Pictures(string to, Trouble no)
        {
            Directory.CreateDirectory(to); Func<string, string> n = x => System.IO.Path.Combine(to, x + ".png");
            if (no != null) { Trouble(no); Draw(n("damaged")); return; }
            Ask(); Draw(n("ask")); if (remove) { foreach (var k in kinds) Get<CheckBox>("T_" + k).IsChecked = k == "saves" || k == "game"; Draw(n("ticked")); Sure(); Draw(n("sure")); Working("Removing Calypso", null, null); Bar(.4, "Taking Calypso away"); Draw(n("away")); Gone(); Draw(n("gone")); return; }
            Working("Installing Calypso", "Stop", () => { }); Bar(.62, "Unpacking"); Draw(n("work")); Done(); Draw(n("done"));
            Trouble(new Trouble("There is not enough room", "Calypso needs 907 MB here. The drive C:\\ has 312 MB free. Make room, or choose a folder on another drive.")); Draw(n("room")); Trouble(Place.NoWrite("C:\\Program Files\\Calypso")); Draw(n("write")); Trouble(new Trouble("Calypso is open", "Close Calypso, then try again.")); Draw(n("open"));
        }
    }

    public sealed class Window : System.Windows.Window
    {
        readonly Page page;
        public Window(Package p, Trouble no, bool remove, string dir)
        {
            Title = "Calypso Setup"; WindowStyle = WindowStyle.None; ResizeMode = ResizeMode.CanMinimize; SizeToContent = SizeToContent.WidthAndHeight; WindowStartupLocation = WindowStartupLocation.CenterScreen; Background = new SolidColorBrush(Color.FromRgb(0x12, 6, 5));
            page = new Page(p, remove, Place.Clean(dir ?? App.Usual)); page.Close = Close; page.Owner = () => new WindowInteropHelper(this).Handle; Content = page.Root; if (no != null) page.Trouble(no); else page.Ask();
            ((Grid)page.Root.FindName("Top")).MouseLeftButtonDown += (_, e) => { if (e.ButtonState == MouseButtonState.Pressed) DragMove(); };
            ((Button)page.Root.FindName("Small")).Click += (_, e) => WindowState = WindowState.Minimized; ((Button)page.Root.FindName("Shut")).Click += (_, e) => Close();
            if (App.Hidden) { WindowStartupLocation = WindowStartupLocation.Manual; Left = Top = -9000; ShowInTaskbar = ShowActivated = false; var t = new System.Windows.Threading.DispatcherTimer { Interval = TimeSpan.FromSeconds(.4) }; t.Tick += (_, e) => page.Press(); t.Start(); }
            KeyDown += (_, e) => { if (e.Key == Key.Escape) page.Esc(); }; Closing += (_, e) => { if (page.Busy) { e.Cancel = true; page.Esc(); } };
        }
        public static void Pictures(Package p, Trouble no, string dir, string to) { new Page(p, false, dir ?? "C:\\Games\\Calypso").Pictures(to, no); }
        public static void Pictures(Package p, string dir, string to) { new Page(p, true, dir).Pictures(to, null); }
    }
}
