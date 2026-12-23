namespace SWGBModern.Core;

/// <summary>
/// The zoom as the player chose it, in percent (100: none that way), and the zoom a
/// battle starts with (below 100: only the interface is scaled up).
/// </summary>
public sealed record ZoomSettings(int Out, int In, int Start)
{
    public static ZoomSettings Load(IniFile ini)
    {
        if (!ini.GetBool("Zoom", "Enabled", false)) return new(100, 100, 100);
        int start = Math.Clamp(ini.GetInt("Zoom", "Start", 100), 40, 100);
        int most = Math.Clamp(ini.GetInt("Zoom", "MaxOut", 70), 40, 100);
        // The start needs a MaxOut at least as far out, so the player's own is kept beside it.
        return new(start < 100 ? Math.Clamp(ini.GetInt("Zoom", "ChosenMaxOut", 100), 40, 100) : most, Math.Clamp(ini.GetInt("Zoom", "MaxIn", 125), 100, 200), start);
    }

    public void Save(IniFile ini)
    {
        ini.Set("Zoom", "Enabled", Out < 100 || In > 100 || Start < 100);
        ini.Set("Zoom", "MaxOut", Math.Min(Out, Start));
        ini.Set("Zoom", "MaxIn", In);
        ini.Set("Zoom", "Start", Start);
        if (Start < 100) ini.Set("Zoom", "ChosenMaxOut", Out);
    }
}
