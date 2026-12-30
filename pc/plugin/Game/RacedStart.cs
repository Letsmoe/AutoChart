using System;
using AutoChart.Logic;

namespace AutoChart.Game;

// Playing one of the site's levels against the ghost that the player chose for it.
internal sealed class RacedStart
{
    private const string LoadingText = "Loading the ghost";

    private readonly ModServices services;
    private readonly LevelStarter starter;
    // Of a level that waits for its ghost.
    private Action<string>? waitingNotice;

    public RacedStart(ModServices services, LevelStarter starter)
    {
        this.services = services;
        this.starter = starter;
    }

    // Such as "vs Mia"; empty if nobody is raced.
    public string OpponentText(CommunityLevel level, string difficulty)
    {
        RaceOpponent? opponent = services.Race.OpponentOn(level.Hash, difficulty);
        if (opponent == null)
        {
            return "";
        }
        if (services.Accessible.Options.ChangeLevels)
        {
            return "Paused";
        }
        return "vs " + opponent.Name;
    }

    // Starts the installed level once the ghost is there, if one is raced. Tells what it waits for and why it failed.
    public void Play(CommunityLevel level, string difficulty, Action<string> onNotice)
    {
        string folder = services.Community.FolderOf(level);
        // A changed level neither races nor beats a dare.
        if (services.Accessible.Options.ChangeLevels)
        {
            starter.Play(folder, difficulty, onNotice);
            return;
        }
        if (services.Race.IsChoosingFriend || services.Race.OpponentOn(level.Hash, difficulty) != null)
        {
            waitingNotice = onNotice;
            onNotice(LoadingText);
        }
        services.Race.Prepare(level.Hash, difficulty, () =>
        {
            waitingNotice = null;
            starter.Play(folder, difficulty, onNotice, services.Race.OpponentOn(level.Hash, difficulty));
        });
    }

    // The player went on to something else, so nothing may start any more.
    public void GiveUp()
    {
        Action<string>? notice = waitingNotice;
        waitingNotice = null;
        services.Race.ForgetStart();
        starter.Forget();
        notice?.Invoke("");
    }
}
