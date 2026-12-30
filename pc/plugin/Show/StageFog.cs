using System;
using AutoChart.Native;
using Object = UnityEngine.Object;

namespace AutoChart.Show;

// The fog of the running level's stage.
internal sealed class StageFog : IDisposable
{
    private readonly BloomFogSO? fog;
    private readonly BloomFogEnvironmentParams? usual;
    // A copy, because other levels on the same stage share the usual one.
    private readonly BloomFogEnvironmentParams? changed;

    // Finds it, so the stage has to be loaded.
    public StageFog()
    {
        BloomFogEnvironment environment = Object.FindAnyObjectByType<BloomFogEnvironment>();
        if (environment == null || environment._bloomFog == null || environment._bloomFog.defaultForParams == null)
        {
            return;
        }
        fog = environment._bloomFog;
        usual = fog.defaultForParams;
        changed = Object.Instantiate(usual);
        fog.defaultForParams = changed;
    }

    public void Apply(in ShowFrame frame)
    {
        if (fog == null || usual == null || changed == null)
        {
            return;
        }
        bool isNew = Set(ref changed.attenuation, frame.FogDensity.Or(usual.attenuation));
        isNew |= Set(ref changed.offset, frame.FogOffset.Or(usual.offset));
        isNew |= Set(ref changed.heightFogStartY, frame.FogFloor.Or(usual.heightFogStartY));
        isNew |= Set(ref changed.heightFogHeight, frame.FogHeight.Or(usual.heightFogHeight));
        if (isNew)
        {
            fog.UpdateShaderParams();
        }
    }

    // The game keeps its fog from level to level, so it gets back what it had.
    public void Dispose()
    {
        if (fog == null || changed == null)
        {
            return;
        }
        // Another stage may have brought its own by now.
        if (usual != null && fog.defaultForParams == changed)
        {
            fog.defaultForParams = usual;
            fog.UpdateShaderParams();
        }
        Object.Destroy(changed);
    }

    // True if the number was another one.
    private static bool Set(ref float number, float value)
    {
        bool isNew = number != value;
        number = value;
        return isNew;
    }
}
