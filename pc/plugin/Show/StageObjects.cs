using System;
using System.Collections.Generic;
using System.Linq;
using AutoChart.Native;
using UnityEngine;
using Zenject;
using Pose = AutoChart.Native.Pose;

namespace AutoChart.Show;

// An object of the stage that a show hides, moves or lights.
internal sealed class StageTarget
{
    private readonly bool wasActive;
    private readonly Vector3 restPosition;
    private readonly Quaternion restRotation;
    private readonly Vector3 restScale;
    // What the game keeps to move an object itself, each null if it does not.
    private readonly TrackLaneRing? ring;
    private readonly LightRotationEventEffect? turner;
    private readonly Vector3 ringOffset;
    private readonly float ringDepth;
    private bool isActive;
    // What the game's turning of a ring goes on from.
    private Quaternion? ringTurn;
    private Quaternion lastRingTurn;

    public StageTarget(GameObject target)
    {
        Object = target;
        Place = target.transform;
        wasActive = target.activeSelf;
        isActive = wasActive;
        restPosition = Place.localPosition;
        restRotation = Place.localRotation;
        restScale = Place.localScale;
        Box = target.GetComponent<ParametricBoxController>();
        ring = target.GetComponent<TrackLaneRing>();
        turner = target.GetComponent<LightRotationEventEffect>();
        if (ring != null)
        {
            ringOffset = ring._positionOffset;
            ringDepth = ring._destPosZ;
        }
    }

    public GameObject Object { get; }

    public Transform Place { get; }

    // Numbers of the show's stage parts that change it, in the order of the file.
    public List<int> Parts { get; } = new();

    public bool IsRelit { get; set; }

    public ParametricBoxController? Box { get; }

    public LightPairRotationEventEffect.RotationData? Laser { get; set; }

    // What the show said last.
    public TargetState State { get; private set; } = new() { Glow = 1 };

    public Pose RestPose()
    {
        Vector3 position = Place.position;
        Quaternion rotation = Place.rotation;
        return new Pose
        {
            PositionX = position.x,
            PositionY = position.y,
            PositionZ = position.z,
            RotationX = rotation.x,
            RotationY = rotation.y,
            RotationZ = rotation.z,
            RotationW = rotation.w,
            ScaleX = restScale.x,
            ScaleY = restScale.y,
            ScaleZ = restScale.z,
        };
    }

    // Fields the show does not name are left to the stage, also where the game changes them itself.
    public void Apply(in TargetState state)
    {
        State = state;
        if (Object == null)
        {
            return;
        }
        SetActive(state.Has(TargetFlags.Shown) || (wasActive && !state.Has(TargetFlags.Hidden)));
        if (state.Has(TargetFlags.Moves))
        {
            Place.position = PositionOf(state.Pose);
            StartRingHere();
        }
        if (state.Has(TargetFlags.Turns))
        {
            Place.rotation = RotationOf(state.Pose);
            StartTurnsFrom(Place.localRotation);
            RememberRingTurn();
        }
        if (state.Has(TargetFlags.Resizes))
        {
            Place.localScale = ScaleOf(state.Pose);
        }
    }

    // After the game has turned its rings.
    public void FollowRing()
    {
        if (ringTurn is not Quaternion start || Place == null)
        {
            return;
        }
        Quaternion now = Place.localRotation;
        if (now.Equals(lastRingTurn))
        {
            return;
        }
        Place.localRotation = start * now;
        lastRingTurn = Place.localRotation;
    }

    // The game sets the place and size of a box whenever its colour changes.
    public void FollowBox()
    {
        if (State.Has(TargetFlags.IsMoved))
        {
            Place.position = PositionOf(State.Pose);
        }
        if (State.Has(TargetFlags.IsResized))
        {
            Place.localScale = ScaleOf(State.Pose);
        }
    }

    public void Restore()
    {
        if (Object == null)
        {
            return;
        }
        SetActive(wasActive);
        if (!State.Has(TargetFlags.IsElsewhere))
        {
            return;
        }
        Place.localPosition = restPosition;
        Place.localRotation = restRotation;
        Place.localScale = restScale;
        StartTurnsFrom(restRotation);
        if (ring != null)
        {
            ring._positionOffset = ringOffset;
            ring._destPosZ = ringDepth;
        }
    }

    private static Vector3 PositionOf(in Pose pose)
    {
        return new Vector3(pose.PositionX, pose.PositionY, pose.PositionZ);
    }

    private static Quaternion RotationOf(in Pose pose)
    {
        return new Quaternion(pose.RotationX, pose.RotationY, pose.RotationZ, pose.RotationW);
    }

    private static Vector3 ScaleOf(in Pose pose)
    {
        return new Vector3(pose.ScaleX, pose.ScaleY, pose.ScaleZ);
    }

    private void SetActive(bool isWanted)
    {
        if (isWanted == isActive)
        {
            return;
        }
        Object.SetActive(isWanted);
        isActive = isWanted;
    }

    // What the game does with the ring from now on comes on top.
    private void StartRingHere()
    {
        if (ring == null)
        {
            return;
        }
        ring._positionOffset = Place.localPosition;
        ring._prevPosZ = 0;
        ring._posZ = 0;
        ring._destPosZ = 0;
    }

    private void RememberRingTurn()
    {
        if (ring == null)
        {
            return;
        }
        lastRingTurn = Place.localRotation;
        ringTurn = lastRingTurn;
    }

    private void StartTurnsFrom(Quaternion rotation)
    {
        if (Laser != null)
        {
            Laser.startRotation = rotation;
        }
        if (turner != null)
        {
            turner._startRotation = rotation;
        }
    }
}

// The parts of the running level's stage that a show changes.
internal sealed class StageObjects : IDisposable
{
    private readonly StageAdditions additions = new();
    private readonly StageLamps lamps = new();
    private readonly List<StageTarget> targets = new();
    private readonly Dictionary<GameObject, StageTarget> byObject = new();
    private readonly Dictionary<ParametricBoxController, StageTarget> byBox = new();

    // Finds and duplicates them, so the stage has to be loaded and started. container brings duplicates what they need
    // from the game if their scene has none of its own.
    public StageObjects(NativeShow show, DiContainer container)
    {
        IReadOnlyList<StagePartDescription> parts = show.Description.StageParts;
        if (parts.Count == 0)
        {
            return;
        }
        FindObjects(parts, new StageFinder(show, additions, container));
        FindLasers();
        foreach (StageTarget target in targets)
        {
            show.AddTarget(target.Parts, target.IsRelit, target.RestPose());
            lamps.Add(target, target.IsRelit);
        }
    }

    // Elements that name objects this stage does not have.
    public int MissingElements { get; private set; }

    public string Summary => $"{targets.Count} objects of the stage, {additions.Duplicates.Count} of them duplicates";

    public unsafe void Apply(in ShowFrame frame)
    {
        for (int index = 0; index < targets.Count; index++)
        {
            targets[index].Apply(in frame.Targets[index]);
        }
    }

    // Before the manager tells that its lights have changed.
    public void Light(float stageBrightness, LightWithIdManager manager)
    {
        lamps.Light(stageBrightness, manager);
    }

    public void FollowRings()
    {
        targets.ForEach(target => target.FollowRing());
    }

    public void FollowBox(ParametricBoxController box)
    {
        if (byBox.TryGetValue(box, out StageTarget target))
        {
            target.FollowBox();
        }
    }

    // Puts everything back that is still there.
    public void Dispose()
    {
        lamps.Restore();
        foreach (StageTarget target in Enumerable.Reverse(targets))
        {
            target.Restore();
        }
        additions.Remove();
    }

    // The found ones themselves, or a new duplicate of each.
    private static List<GameObject> WantedObjects(bool wantsDuplicates, List<GameObject> found, StageFinder finder)
    {
        if (!wantsDuplicates)
        {
            return found;
        }
        return found.Select(finder.Duplicate).OfType<GameObject>().ToList();
    }

    private void FindObjects(IReadOnlyList<StagePartDescription> parts, StageFinder finder)
    {
        List<GameObject> found = new();
        for (int index = 0; index < parts.Count; index++)
        {
            StagePartDescription part = parts[index];
            if (part.Copy == 0)
            {
                found = finder.Find(part.Element);
                MissingElements += Convert.ToInt32(found.Count == 0);
            }
            foreach (GameObject wanted in WantedObjects(part.Duplicates, found, finder))
            {
                StageTarget target = TargetOf(wanted);
                target.Parts.Add(index);
                target.IsRelit |= part.IsRelit;
            }
        }
    }

    private StageTarget TargetOf(GameObject wanted)
    {
        if (byObject.TryGetValue(wanted, out StageTarget known))
        {
            return known;
        }
        var target = new StageTarget(wanted);
        targets.Add(target);
        byObject.Add(wanted, target);
        if (target.Box != null)
        {
            byBox.Add(target.Box, target);
        }
        return target;
    }

    private void FindLasers()
    {
        foreach (LightPairRotationEventEffect pair in UnityEngine.Object.FindObjectsByType<LightPairRotationEventEffect>(
                     FindObjectsInactive.Include, FindObjectsSortMode.None))
        {
            FindLaser(pair._rotationDataL);
            FindLaser(pair._rotationDataR);
        }
    }

    private void FindLaser(LightPairRotationEventEffect.RotationData? turn)
    {
        if (turn == null || turn.transform == null)
        {
            return;
        }
        if (byObject.TryGetValue(turn.transform.gameObject, out StageTarget target))
        {
            target.Laser = turn;
        }
    }
}
