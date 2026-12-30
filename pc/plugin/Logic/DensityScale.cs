using System;
using System.Collections.Generic;
using System.Globalization;
using System.Linq;

namespace AutoChart.Logic;

// How many moments with notes per second a level gets, in steps. Every difficulty has a step of its own.
public sealed class DensityScale
{
    public const double Least = 1;
    public const double Most = 11;
    public const double Step = 0.5;

    private const double Extreme = 7;

    private readonly IReadOnlyList<string> difficulties;
    private readonly IReadOnlyList<double> usual;

    // The densities belong to the difficulties, in the same order.
    public DensityScale(IReadOnlyList<string> difficulties, IReadOnlyList<double> usual)
    {
        this.difficulties = difficulties;
        this.usual = usual;
    }

    public static double NearestStep(double density)
    {
        return Math.Round(density / Step, MidpointRounding.AwayFromZero) * Step;
    }

    public static string Text(double density)
    {
        string text = density.ToString("0.0", CultureInfo.InvariantCulture) + " notes/s";
        if (density >= Extreme)
        {
            return "Extreme, " + text;
        }
        return text;
    }

    public double StepOf(LevelSettings settings)
    {
        if (settings.Density != null)
        {
            return settings.Density.Value;
        }
        return NearestStep(usual[difficulties.TakeWhile(name => name != settings.Difficulty).Count()]);
    }

    // At a difficulty's own step the settings are the same as without a density.
    public LevelSettings At(LevelSettings settings, double step)
    {
        int nearest = Enumerable.Range(0, usual.Count).OrderBy(index => Math.Abs(usual[index] - step)).First();
        LevelSettings plain = settings.WithDifficulty(difficulties[nearest]);
        if (StepOf(plain) == step)
        {
            return plain;
        }
        return settings.WithDifficulty(difficulties[nearest], step);
    }
}
