using System;

namespace AutoChart.Native;

// Carries a message that the player can read.
public sealed class AutoChartException : Exception
{
    public AutoChartException(string message)
        : base(message)
    {
    }
}
