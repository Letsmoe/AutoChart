using System;
using System.Collections.Generic;
using System.Linq;
using System.Runtime.InteropServices;
using Newtonsoft.Json.Linq;

namespace AutoChart.Native;

// The colours of the moment: the boost colours while the level uses them.
[StructLayout(LayoutKind.Sequential)]
public struct StageColors
{
    public Rgb Left;
    public Rgb Right;
    public Rgb White;
    public Rgb LeftBoost;
    public Rgb RightBoost;
}

// What a show has to know about the stage for its next frame. Kept, so that a frame allocates nothing.
public sealed class ShowMoment
{
    public double SongSeconds { get; set; }

    public double ClockSeconds { get; set; }

    public double LastFrameSeconds { get; set; }

    public double FrameSeconds { get; set; }

    public StageColors Colors { get; set; }

    // By event type; null if the stage has no lights for it.
    public Rgb?[] EventLights { get; } = new Rgb?[NativeMoment.EventCount];

    // Of all groups, one after the other.
    public Rgb[] Lamps { get; set; } = [];

    public float[] RingTurns { get; set; } = [];

    public float[] LeftLaserTurns { get; set; } = [];

    // As many as on the left.
    public float[] RightLaserTurns { get; set; } = [];
}

public sealed class LampGroup(int id, int lampCount)
{
    public int Id { get; } = id;

    public int LampCount { get; } = lampCount;
}

// What one copy of an element makes of the stage's own objects.
public sealed class StagePartDescription(JToken part)
{
    public int Element { get; } = (int)part["element"]!;

    public int Copy { get; } = (int)part["copy"]!;

    // Whether it changes duplicates instead of the objects it finds.
    public bool Duplicates { get; } = (bool)part["duplicates"]!;

    public bool IsRelit { get; } = (bool)part["isRelit"]!;
}

public sealed class ShowDescription
{
    public ShowDescription(JObject content)
    {
        ElementCount = (int)content["elements"]!;
        CopyCount = (int)content["copies"]!;
        ChangesBrightness = (bool)content["changesBrightness"]!;
        ChangesFog = (bool)content["changesFog"]!;
        StageParts = content["stageParts"]!.Select(part => new StagePartDescription(part)).ToList();
    }

    public int ElementCount { get; }

    public int CopyCount { get; }

    public bool ChangesBrightness { get; }

    public bool ChangesFog { get; }

    public IReadOnlyList<StagePartDescription> StageParts { get; }
}

// A level's light show. Opens on any thread and is then used from one at a time.
public sealed unsafe class NativeShow : IDisposable
{
    private const int NumbersPerLamp = 3;

    private IntPtr handle;
    private int lampCount;

    private NativeShow(IntPtr handle)
    {
        this.handle = handle;
        Description = new ShowDescription(JObject.Parse(Answer(ShowCalls.Describe(handle, out IntPtr error), error)));
    }

    ~NativeShow()
    {
        Close();
    }

    public ShowDescription Description { get; }

    // Null if the difficulty has no show.
    public static NativeShow? Open(string levelFolder, string characteristic, string difficulty, float beatsPerMinute, bool isCalm)
    {
        var request = new JObject
        {
            ["levelFolder"] = levelFolder,
            ["characteristic"] = characteristic,
            ["difficulty"] = difficulty,
            ["beatsPerMinute"] = beatsPerMinute,
            ["isCalm"] = isCalm,
        };
        IntPtr handle = ShowCalls.Open(NativeText.Encode(request.ToString()), out IntPtr error);
        RefuseError(error);
        if (handle == IntPtr.Zero)
        {
            return null;
        }
        return new NativeShow(handle);
    }

    // A mesh of the library, which stays as long as the game runs.
    public static PieceMesh PieceMeshOf(int kind, int detail)
    {
        if (ShowCalls.GetPieceMesh(kind, detail, out PieceMesh mesh) == 0)
        {
            throw new AutoChartException($"There is no piece {kind}.");
        }
        return mesh;
    }

    public void AddPaths(IEnumerable<string> paths)
    {
        ShowCalls.AddPaths(Handle, NativeText.Encode(new JArray(paths).ToString()), out IntPtr error);
        RefuseError(error);
    }

    // The numbers of the paths, counted from the first one that was added.
    public IReadOnlyList<int> Find(int element)
    {
        return JArray.Parse(Answer(ShowCalls.Find(Handle, element, out IntPtr error), error)).Select(index => (int)index).ToList();
    }

    // Its states stand in the frames in the order in which the targets were added.
    public void AddTarget(IReadOnlyCollection<int> stageParts, bool isRelit, in Pose rest)
    {
        ShowCalls.AddTarget(Handle, stageParts.ToArray(), stageParts.Count, Convert.ToInt32(isRelit), in rest, out IntPtr error);
        RefuseError(error);
    }

    // The groups by rising number.
    public void SetStage(bool hasInstances, IReadOnlyCollection<LampGroup> groups)
    {
        var listed = new JArray(groups.Select(group => new JObject { ["id"] = group.Id, ["lamps"] = group.LampCount }));
        var stage = new JObject { ["hasInstances"] = hasInstances, ["groups"] = listed };
        ShowCalls.SetStage(Handle, NativeText.Encode(stage.ToString()), out IntPtr error);
        RefuseError(error);
        lampCount = groups.Sum(group => group.LampCount);
    }

    // What the frame points to holds until the next one.
    public ShowFrame Update(ShowMoment moment)
    {
        if (moment.Lamps.Length != lampCount || moment.LeftLaserTurns.Length != moment.RightLaserTurns.Length)
        {
            throw new ArgumentException("The stage has other lights than before.");
        }
        var native = new NativeMoment
        {
            SongSeconds = moment.SongSeconds,
            ClockSeconds = moment.ClockSeconds,
            LastFrameSeconds = moment.LastFrameSeconds,
            FrameSeconds = moment.FrameSeconds,
            Colors = moment.Colors,
            RingCount = moment.RingTurns.Length,
            LaserCount = moment.LeftLaserTurns.Length,
        };
        FillEventLights(ref native, moment.EventLights);
        fixed (Rgb* lamps = moment.Lamps)
        fixed (float* rings = moment.RingTurns, leftLasers = moment.LeftLaserTurns, rightLasers = moment.RightLaserTurns)
        {
            native.Lamps = (float*)lamps;
            native.RingTurns = rings;
            native.LeftLaserTurns = leftLasers;
            native.RightLaserTurns = rightLasers;
            ShowCalls.Update(Handle, &native, out ShowFrame frame, out IntPtr error);
            RefuseError(error);
            return frame;
        }
    }

    public void Dispose()
    {
        Close();
        GC.SuppressFinalize(this);
    }

    private static void FillEventLights(ref NativeMoment native, Rgb?[] lights)
    {
        for (int type = 0; type < lights.Length; type++)
        {
            if (lights[type] is not Rgb light)
            {
                continue;
            }
            native.HasEventLight[type] = 1;
            native.EventLights[type * NumbersPerLamp] = light.Red;
            native.EventLights[type * NumbersPerLamp + 1] = light.Green;
            native.EventLights[type * NumbersPerLamp + 2] = light.Blue;
        }
    }

    private static string Answer(IntPtr answer, IntPtr error)
    {
        RefuseError(error);
        return NativeText.Take(answer);
    }

    private static void RefuseError(IntPtr error)
    {
        if (error != IntPtr.Zero)
        {
            throw new AutoChartException(NativeText.Take(error));
        }
    }

    private IntPtr Handle
    {
        get
        {
            if (handle == IntPtr.Zero)
            {
                throw new ObjectDisposedException(nameof(NativeShow));
            }
            return handle;
        }
    }

    private void Close()
    {
        if (handle == IntPtr.Zero)
        {
            return;
        }
        ShowCalls.Close(handle);
        handle = IntPtr.Zero;
    }
}
