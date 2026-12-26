using Avalonia;
using Avalonia.Controls;
using SWGBModern.Core;

namespace SWGBModern;

/// <summary>Name and program of a new mod, with what was found in its folder.</summary>
public sealed class ModDialog : LauncherDialog
{
    public sealed record Choice(string Name, GameVariant Runs);

    public ModDialog(List<ProgramChoice> programs, GameVariant suggested, string summary, string name, ModLibrary library) : base(T("Add a mod"), 560)
    {
        var box = new TextBox { Text = name, Margin = new Thickness(0, 4, 0, 12) };
        var runs = new ComboBox { ItemsSource = programs, SelectedItem = programs.First(p => p.Value == suggested), Margin = new Thickness(0, 4, 0, 12) };
        var wrong = Line("", "Accent");
        var create = Button(T("Create"), () => Close(new Choice(box.Text!.Trim(), ((ProgramChoice)runs.SelectedItem!).Value)), main: true);
        var p = new StackPanel { Margin = new Thickness(16) };
        p.Children.AddRange([Line(T("Name")), box, Line(T("Game executable")), runs, Line(summary), wrong, Row(create, Button(T("Cancel"), Close))]);
        void Check() { wrong.Text = library.NameProblem(box.Text ?? "") ?? ""; create.IsEnabled = wrong.Text == ""; }
        box.TextChanged += (_, _) => Check();
        Check();
        Content = p;
    }
}
