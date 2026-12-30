using System;
using System.Collections.Generic;
using System.Linq;

namespace AutoChart.Logic;

public enum PlayingHands
{
    Both,
    Left,
    Right,
}

// How levels are changed so that they can be played with one hand, sitting or without crouching.
public readonly struct AccessibleOptions
{
    private const string LeftHand = "left";
    private const string RightHand = "right";
    private const string Seated = "seated";
    private const string WithoutCrouching = "standing";

    public AccessibleOptions(PlayingHands hands, bool isSeated, bool isWithoutCrouching)
    {
        Hands = hands;
        IsSeated = isSeated;
        IsWithoutCrouching = isWithoutCrouching;
    }

    public PlayingHands Hands { get; }

    public bool IsSeated { get; }

    public bool IsWithoutCrouching { get; }

    public bool ChangeLevels => Hands != PlayingHands.Both || IsSeated || IsWithoutCrouching;

    // Reads what ToString wrote.
    public static AccessibleOptions Parse(string text)
    {
        string[] words = text.Split(' ');
        PlayingHands hands = PlayingHands.Both;
        if (words.Contains(LeftHand))
        {
            hands = PlayingHands.Left;
        }
        if (words.Contains(RightHand))
        {
            hands = PlayingHands.Right;
        }
        return new AccessibleOptions(hands, words.Contains(Seated), words.Contains(WithoutCrouching));
    }

    public AccessibleOptions WithHands(PlayingHands hands)
    {
        return new AccessibleOptions(hands, IsSeated, IsWithoutCrouching);
    }

    public AccessibleOptions WithSeated(bool isSeated)
    {
        return new AccessibleOptions(Hands, isSeated, IsWithoutCrouching);
    }

    public AccessibleOptions WithoutAnyCrouching(bool isWithoutCrouching)
    {
        return new AccessibleOptions(Hands, IsSeated, isWithoutCrouching);
    }

    // In the generator's words, such as "left seated standing".
    public override string ToString()
    {
        var words = new List<string>();
        if (Hands == PlayingHands.Left)
        {
            words.Add(LeftHand);
        }
        if (Hands == PlayingHands.Right)
        {
            words.Add(RightHand);
        }
        if (IsSeated)
        {
            words.Add(Seated);
        }
        if (IsWithoutCrouching)
        {
            words.Add(WithoutCrouching);
        }
        return string.Join(" ", words);
    }
}

// The player's choice, and what the level that runs, or ran last, was changed by.
public sealed class AccessibleRuns
{
    // Said wherever a changed run shows up.
    public const string NotCountedText = "Changed level: this run doesn't count";

    private readonly SettingsFile settings;

    public AccessibleRuns(SettingsFile settings)
    {
        this.settings = settings;
        Options = settings.Accessible;
    }

    public event Action? Changed;

    public AccessibleOptions Options { get; private set; }

    public AccessibleOptions RunOptions { get; private set; }

    // Then the score must not count anywhere.
    public bool IsRunChanged => RunOptions.ChangeLevels;

    public void Choose(AccessibleOptions options)
    {
        if (options.Equals(Options))
        {
            return;
        }
        Options = options;
        settings.Accessible = options;
        Changed?.Invoke();
    }

    // A level for one saber already is one handed.
    public void Begin(bool isForOneSaber)
    {
        RunOptions = Options;
        if (isForOneSaber)
        {
            RunOptions = Options.WithHands(PlayingHands.Both);
        }
    }

    // Missions and matches against others stay as they are.
    public void BeginUnchanged()
    {
        RunOptions = default;
    }
}
