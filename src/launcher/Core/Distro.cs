using System.IO;

namespace SWGBModern.Core;

/// <summary>Which Linux this is, and how Wine is installed there. Command is null where nothing can be installed with one.</summary>
public sealed record Distro(string Name, string? Command)
{
    // The game is a 32-bit program. Debian, Ubuntu and openSUSE Tumbleweed have that part of Wine in a
    // package of its own; Arch and Fedora build Wine so that it is always there. docs/Linux.md says the same.
    private const string Debian = "sudo dpkg --add-architecture i386 && sudo apt update && sudo apt install wine wine32:i386",
        Arch = "sudo pacman -Syu wine", Fedora = "sudo dnf install wine", Suse = "sudo zypper install wine", Tumbleweed = "sudo zypper install wine wine-32bit";

    public static Distro This() => From(Read("/etc/os-release") ?? Read("/usr/lib/os-release") ?? "", File.Exists("/run/ostree-booted"));

    /// <summary>osRelease: the text of /etc/os-release. image: the system can only be changed as a whole (Silverblue, Bazzite).</summary>
    public static Distro From(string osRelease, bool image)
    {
        var values = osRelease.Split('\n').Select(l => l.Trim().Split('=', 2)).Where(p => p.Length == 2).GroupBy(p => p[0]).ToDictionary(g => g.Key, g => g.Last()[1].Trim('"', '\''));
        string Value(string key) => values.GetValueOrDefault(key, "");
        var name = new[] { Value("PRETTY_NAME"), Value("NAME") }.FirstOrDefault(n => n != "") ?? "Linux";
        // its own name first, then the ones it is made from
        var ids = (Value("ID") + " " + Value("ID_LIKE")).ToLowerInvariant().Split(' ', StringSplitOptions.RemoveEmptyEntries);
        if (image || ids.FirstOrDefault() is "steamos" or "nixos" or "bazzite") return new(name, null);
        foreach (var id in ids)
            switch (id)
            {
                case "debian" or "ubuntu": return new(name, Debian);
                case "arch": return new(name, Arch);
                case "fedora": return new(name, Fedora);
                case "opensuse-tumbleweed": return new(name, Tumbleweed);
                case "suse" or "opensuse" or "opensuse-leap": return new(name, Suse);
                case "rhel" or "centos": return new(name, null);       // Wine is not in their own packages, but "fedora" follows in ID_LIKE
            }
        return new(name, null);
    }

    private static string? Read(string file)
    {
        try { return File.ReadAllText(file); }
        catch (Exception e) when (e is IOException or UnauthorizedAccessException) { return null; }
    }
}
