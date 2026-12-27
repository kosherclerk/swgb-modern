using System.Diagnostics;
using System.IO;

namespace SWGBModern.Core;

public enum Packages { Unknown, Apt, Dnf, Pacman, Zypper, RpmOstree }

/// <summary>
/// Which Linux this is, and how its own package manager installs Wine. docs/Linux.md says the same.
/// Needs32: its 64-bit Wine can't run 32-bit programs, so that part is needed too. NoWinetricks: not in the enabled sources.
/// </summary>
public sealed record Distro(string Name, Packages Manager, bool Needs32 = false, bool NoWinetricks = false)
{
    public static Distro This()
    {
        var d = From(Read("/etc/os-release") ?? Read("/usr/lib/os-release") ?? "", File.Exists("/run/ostree-booted"));
        if (d.Manager != Packages.Apt) return d;
        // Up to Debian 13 and Ubuntu 24.04, Wine is built without the 32-bit part, later with it. Their package says which it is.
        var wine = Ask("wine64");         // empty: the lists of packages were never loaded, so they say nothing about winetricks either
        return d with { Needs32 = Recommends32(wine), NoWinetricks = wine != "" && Ask("winetricks") == "" };
    }

    /// <summary>osRelease: the text of /etc/os-release. image: the system is changed as a whole (Silverblue, Bazzite).</summary>
    public static Distro From(string osRelease, bool image)
    {
        var values = osRelease.Split('\n').Select(l => l.Trim().Split('=', 2)).Where(p => p.Length == 2).GroupBy(p => p[0]).ToDictionary(g => g.Key, g => g.Last()[1].Trim('"', '\''));
        string Value(string key) => values.GetValueOrDefault(key, "");
        var name = new[] { Value("PRETTY_NAME"), Value("NAME") }.FirstOrDefault(n => n != "") ?? "Linux";
        // its own name first, then the ones it is made from
        foreach (var id in (Value("ID") + " " + Value("ID_LIKE")).ToLowerInvariant().Split(' ', StringSplitOptions.RemoveEmptyEntries))
            switch (id)
            {
                case "debian" or "ubuntu": return new(name, Packages.Apt);
                case "arch": return new(name, Packages.Pacman);
                case "fedora": return new(name, image ? Packages.RpmOstree : Packages.Dnf);
                case "suse" or "opensuse": return new(name, image ? Packages.Unknown : Packages.Zypper);
                case "steamos" or "rhel" or "centos": return new(name, Packages.Unknown);       // a read-only system; Wine isn't in their own packages
            }
        return new(name, Packages.Unknown);
    }

    /// <summary>package: what "apt-cache show wine64" prints.</summary>
    public static bool Recommends32(string package) => package.Split('\n').Any(l => (l.StartsWith("Recommends:") || l.StartsWith("Depends:")) && l.Contains("wine32"));

    /// <summary>The line for a terminal, or null. wine: Wine itself is missing or can't run the game.</summary>
    public string? Command(bool wine, bool winetricks) => List(wine, winetricks) is not { } list ? null : Manager switch
    {
        Packages.Apt => (Part32(wine) ? "sudo dpkg --add-architecture i386 && " : "") + "sudo apt update && sudo apt install " + list,
        Packages.Dnf => "sudo dnf install " + list,
        Packages.Pacman => "sudo pacman -Syu " + list,
        Packages.Zypper => "sudo zypper install " + list,
        _ => "rpm-ostree install " + list,
    };

    /// <summary>The same for LinuxSetup.Install, which can't answer questions. Null where the PC has to be restarted afterwards.</summary>
    public string? Script(bool wine, bool winetricks) => List(wine, winetricks) is not { } list ? null : Manager switch
    {
        Packages.Apt => (Part32(wine) ? "dpkg --add-architecture i386 && " : "") + "apt-get update && DEBIAN_FRONTEND=noninteractive apt-get install -y " + list,
        Packages.Dnf => "dnf install -y " + list,
        Packages.Pacman => "pacman -S --needed --noconfirm " + list,     // without -y: Arch doesn't support updating only some packages
        Packages.Zypper => "zypper --non-interactive install " + list,
        _ => null,
    };

    private bool Part32(bool wine) => wine && Needs32 && Manager == Packages.Apt;

    private string? List(bool wine, bool winetricks)
    {
        if (Manager == Packages.Unknown) return null;
        var list = new List<string>();
        if (wine) list.Add("wine");
        if (wine && Needs32 && Manager is Packages.Apt or Packages.Zypper) list.Add(Manager == Packages.Apt ? "wine32:i386" : "wine-32bit");
        if (winetricks && !NoWinetricks) { list.Add("winetricks"); if (Manager is Packages.Apt or Packages.Zypper) list.Add("cabextract"); }      // the others install that with it
        return list.Count == 0 ? null : string.Join(' ', list);
    }

    private static string Ask(string package)
    {
        try
        {
            using var p = Process.Start(new ProcessStartInfo("apt-cache", ["show", "--no-all-versions", package]) { UseShellExecute = false, RedirectStandardOutput = true, RedirectStandardError = true })!;
            var text = p.StandardOutput.ReadToEndAsync();
            if (!p.WaitForExit(5000)) { p.Kill(true); return ""; }
            return text.Result.Trim();
        }
        catch (Exception e) when (e is System.ComponentModel.Win32Exception or InvalidOperationException or AggregateException) { return ""; }
    }

    private static string? Read(string file)
    {
        try { return File.ReadAllText(file); }
        catch (Exception e) when (e is IOException or UnauthorizedAccessException) { return null; }
    }
}
