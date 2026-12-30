using System;
using AutoChart.Game;
using AutoChart.Menu;
using AutoChart.Native;
using AutoChart.Plays;
using AutoChart.Sabers;
using AutoChart.Show;
using IPA;
using IPA.Logging;
using SiraUtil.Zenject;
using Zenject;

namespace AutoChart;

[Plugin(RuntimeOptions.SingleStartInit)]
public sealed class Plugin
{
    private readonly Logger logger;

    private ModServices? services;
    private StartFailure? failure;

    [Init]
    public Plugin(Logger logger, Zenjector zenjector)
    {
        this.logger = logger;
        zenjector.Install(Location.App, InstallWork);
        zenjector.Install(Location.StandardPlayer, InstallLevel);
        zenjector.Install(Location.Menu, InstallMenu);
    }

    [OnStart]
    public void Start()
    {
        try
        {
            services = ModServices.Start(logger);
            logger.Info("The generator is ready");
        }
        catch (AutoChartException problem)
        {
            FailWith(problem, problem.Message);
        }
        catch (Exception problem)
        {
            FailWith(problem, "AutoChart could not start. The game's log says why.");
        }
        if (services != null)
        {
            ChangeGame(services);
        }
    }

    [OnExit]
    public void Exit()
    {
        services?.Pause();
    }

    private void ChangeGame(ModServices running)
    {
        ShowPatches.Decoration = new LevelDecoration(logger);
        GamePatches.Install(typeof(ShowPatches), "Levels are shown without their light shows", logger);
        SaberPatches.Sabers = new LevelSabers(running.Sabers, running.Folders, logger);
        GamePatches.Install(typeof(SaberPatches), "Levels are played with the game's sabers", logger);
        AccessiblePatches.Level = new AccessibleLevel(running.Accessible, logger);
        GamePatches.Install(typeof(AccessiblePatches), "Levels cannot be changed for one hand or sitting", logger);
        // Has to know first whether the level is changed.
        GhostPatches.Stage = new GhostStage(running, logger);
        GamePatches.Install(typeof(GhostPatches), "Races are run without the ghost", logger);
        PlayPatches.Recorder = new PlayRecorder(running, logger);
        GamePatches.Install(typeof(PlayPatches), "Plays are not recorded", logger);
    }

    private void FailWith(Exception problem, string message)
    {
        logger.Critical(problem);
        failure = new StartFailure(message);
    }

    private void InstallWork(DiContainer container)
    {
        if (services == null)
        {
            return;
        }
        container.BindInstance(services).AsSingle();
        container.BindInterfacesTo<WorkLoop>().AsSingle();
    }

    private void InstallLevel(DiContainer container)
    {
        if (services != null)
        {
            container.BindInterfacesTo<ScoreGuard>().AsSingle();
        }
    }

    private void InstallMenu(DiContainer container)
    {
        if (failure != null)
        {
            container.BindInstance(failure).AsSingle();
            container.BindInterfacesTo<FailureEntry>().AsSingle();
        }
        if (services == null)
        {
            return;
        }
        container.BindInstance(logger)
            .WhenInjectedInto(typeof(LevelStarter), typeof(MenuViewController), typeof(MenuSabers), typeof(SaberPictures));
        container.BindInterfacesAndSelfTo<SpriteCache>().AsSingle();
        container.BindInterfacesAndSelfTo<PlayerPictures>().AsSingle();
        container.BindInterfacesAndSelfTo<SaberPictures>().AsSingle();
        container.BindInterfacesAndSelfTo<PreviewPlayer>().AsSingle();
        container.BindInterfacesAndSelfTo<LevelStarter>().AsSingle();
        container.Bind<MenuViewController>().FromNewComponentAsViewController().AsSingle();
        container.Bind<AccountViewController>().FromNewComponentAsViewController().AsSingle();
        container.Bind<AccessibilityViewController>().FromNewComponentAsViewController().AsSingle();
        container.BindInterfacesTo<AccessibilityTab>().AsSingle();
        container.BindInterfacesTo<MenuSabers>().AsSingle();
        container.Bind<MenuFlowCoordinator>().FromNewComponentOnNewGameObject().AsSingle();
        container.BindInterfacesTo<MenuEntry>().AsSingle();
    }
}
