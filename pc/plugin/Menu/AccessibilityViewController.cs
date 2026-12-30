using AutoChart.Game;
using HMUI;
using Zenject;

namespace AutoChart.Menu;

// The panel to the right: how the player plays, below it their music folder and above it a newer version of the mod.
internal sealed class AccessibilityViewController : ViewController
{
    private ModServices services = null!;
    private MenuViewController menu = null!;
    private AccessibilityPanel? accessibility;
    private MusicPart? music;
    private UpdatePart? update;

    [Inject]
    public void Construct(ModServices services, MenuViewController menu)
    {
        this.services = services;
        this.menu = menu;
    }

    protected override void DidActivate(bool firstActivation, bool addedToHierarchy, bool screenSystemEnabling)
    {
        if (!firstActivation)
        {
            return;
        }
        Widgets.AddBackground(transform, AccessibilityPanel.Background);
        accessibility = new AccessibilityPanel(transform, services.Accessible);
        music = new MusicPart(transform, services.Importer, menu.ChooseFolder);
        update = new UpdatePart(transform, services.Updates);
    }

    protected override void OnDestroy()
    {
        accessibility?.Dispose();
        music?.Dispose();
        update?.Dispose();
        base.OnDestroy();
    }

    private void Update()
    {
        update?.ShowProgress();
    }
}
