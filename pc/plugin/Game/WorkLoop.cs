using System;
using System.Collections.Generic;
using BeatSaberMarkupLanguage;
using UnityEngine.SceneManagement;
using Zenject;

namespace AutoChart.Game;

// Moves the background work on while the player is in the menu and stops it for everything else.
internal sealed class WorkLoop : IInitializable, ITickable, IDisposable
{
    private const string GameSceneName = "GameCore";

    private readonly ModServices services;
    private readonly GameScenesManager scenesManager;
    private bool isGameSceneActive;

    public WorkLoop(ModServices services, GameScenesManager scenesManager)
    {
        this.services = services;
        this.scenesManager = scenesManager;
    }

    public void Initialize()
    {
        isGameSceneActive = SceneManager.GetActiveScene().name == GameSceneName;
        scenesManager.transitionDidStartEvent += HandleTransitionStart;
        SceneManager.activeSceneChanged += HandleSceneChange;
        services.Levels.IsInQuietMenu = IsMainMenuOpen;
    }

    public void Tick()
    {
        if (isGameSceneActive || scenesManager.isInTransition)
        {
            return;
        }
        services.Resume();
        services.Tick();
    }

    public void Dispose()
    {
        scenesManager.transitionDidStartEvent -= HandleTransitionStart;
        SceneManager.activeSceneChanged -= HandleSceneChange;
        services.Levels.IsInQuietMenu = () => false;
        services.Pause();
    }

    private static bool IsMainMenuOpen()
    {
        MainFlowCoordinator mainMenu = BeatSaberUI.MainFlowCoordinator;
        if (mainMenu == null)
        {
            return false;
        }
        HMUI.FlowCoordinator open = mainMenu.YoungestChildFlowCoordinatorOrSelf();
        return open == mainMenu || open is Menu.MenuFlowCoordinator;
    }

    private void HandleTransitionStart(GameScenesManager.SceneTransitionType type, float duration)
    {
        services.Pause();
    }

    private void HandleSceneChange(Scene previous, Scene next)
    {
        isGameSceneActive = next.name == GameSceneName;
        if (isGameSceneActive)
        {
            services.Pause();
        }
    }
}
