using System;
using AutoChart.Game;
using AutoChart.Logic;
using BeatSaberMarkupLanguage;
using BeatSaberMarkupLanguage.MenuButtons;
using HMUI;
using Zenject;

namespace AutoChart.Menu;

internal sealed class MenuFlowCoordinator : FlowCoordinator
{
    private MainFlowCoordinator mainMenu = null!;
    private MenuViewController center = null!;
    private AccountViewController account = null!;
    private AccessibilityViewController accessibility = null!;
    private GeneratorDescription description = null!;

    [Inject]
    public void Construct(MainFlowCoordinator mainMenu, MenuViewController center, AccountViewController account,
        AccessibilityViewController accessibility, ModServices services)
    {
        description = services.Description;
        this.mainMenu = mainMenu;
        this.center = center;
        this.account = account;
        this.accessibility = accessibility;
    }

    protected override void DidActivate(bool firstActivation, bool addedToHierarchy, bool screenSystemEnabling)
    {
        if (firstActivation)
        {
            SetTitle(description.ModName);
            showBackButton = true;
        }
        if (addedToHierarchy)
        {
            ProvideInitialViewControllers(center, account, accessibility);
        }
    }

    protected override void BackButtonWasPressed(ViewController topViewController)
    {
        mainMenu.DismissFlowCoordinator(this);
    }
}

// The entry in the game's main menu.
internal sealed class MenuEntry : IInitializable, IDisposable
{
    private readonly MainFlowCoordinator mainMenu;
    private readonly MenuFlowCoordinator menu;
    private readonly MenuButtons buttons;
    private readonly MenuButton button;

    public MenuEntry(MainFlowCoordinator mainMenu, MenuFlowCoordinator menu, MenuButtons buttons, ModServices services)
    {
        this.mainMenu = mainMenu;
        this.menu = menu;
        this.buttons = buttons;
        button = new MenuButton(services.Description.ModName, "Turn your music into levels", Open, true);
    }

    public void Initialize()
    {
        buttons.RegisterButton(button);
    }

    public void Dispose()
    {
        buttons.UnregisterButton(button);
    }

    private void Open()
    {
        mainMenu.PresentFlowCoordinator(menu);
    }
}

// Takes the entry's place when the mod could not start and says why.
internal sealed class FailureEntry : IInitializable
{
    private readonly MenuButtons buttons;
    private readonly StartFailure failure;

    public FailureEntry(MenuButtons buttons, StartFailure failure)
    {
        this.buttons = buttons;
        this.failure = failure;
    }

    public void Initialize()
    {
        buttons.RegisterButton(new MenuButton("AutoChart", failure.Message, null, false));
    }
}

internal sealed class StartFailure
{
    public StartFailure(string message)
    {
        Message = message;
    }

    public string Message { get; }
}
