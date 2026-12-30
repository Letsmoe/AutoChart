using System;
using System.Collections.Generic;
using System.Linq;
using AutoChart.Native;
using UnityEngine;
using UnityEngine.SceneManagement;
using Zenject;
using Object = UnityEngine.Object;

namespace AutoChart.Show;

// What has to be undone for the next level.
internal sealed class StageAdditions
{
    public List<GameObject> Duplicates { get; } = new();

    // The managers that got duplicated rings, with the ones they had.
    public Dictionary<TrackLaneRingsManager, TrackLaneRing[]> UsualRings { get; } = new();

    public void Remove()
    {
        foreach (KeyValuePair<TrackLaneRingsManager, TrackLaneRing[]> rings in UsualRings.Where(rings => rings.Key != null))
        {
            rings.Key._rings = rings.Value;
        }
        foreach (GameObject duplicate in Duplicates.Where(duplicate => duplicate != null))
        {
            Object.Destroy(duplicate);
        }
        UsualRings.Clear();
        Duplicates.Clear();
    }
}

// Knows the paths of all objects of the running level's stage, and makes duplicates of them.
internal sealed class StageFinder
{
    // Objects with all that belongs to them. A file of a few bytes could ask for a stage as large as wanted.
    private const int MostDuplicatedObjects = 50_000;

    private readonly NativeShow show;
    private readonly StageAdditions additions;
    private readonly DiContainer container;
    // In the order in which the show knows their paths.
    private readonly List<GameObject> objects = new();
    private readonly List<string> newPaths = new();
    private readonly HashSet<Transform> known = new();
    private int duplicatedObjects;

    // container brings duplicates what they need from the game if their scene has none of its own.
    public StageFinder(NativeShow show, StageAdditions additions, DiContainer container)
    {
        this.show = show;
        this.additions = additions;
        this.container = container;
        for (int index = 0; index < SceneManager.sceneCount; index++)
        {
            AddSceneIfStage(SceneManager.GetSceneAt(index));
        }
        // Some stages have them in another scene.
        foreach (TrackLaneRing ring in AllOnStages<TrackLaneRing>().Where(ring => !known.Contains(ring.transform)))
        {
            AddAll(ring.transform, PathOf(ring.transform));
        }
    }

    public List<GameObject> Find(int element)
    {
        if (newPaths.Count > 0)
        {
            show.AddPaths(newPaths);
            newPaths.Clear();
        }
        return show.Find(element).Select(index => objects[index]).ToList();
    }

    // Null if there are too many already. The duplicate can be found from then on.
    public GameObject? Duplicate(GameObject original)
    {
        int size = original.GetComponentsInChildren<Transform>(true).Length;
        if (duplicatedObjects + size > MostDuplicatedObjects)
        {
            return null;
        }
        duplicatedObjects += size;
        Transform parent = original.transform.parent;
        GameObject copy = SleepingCopy(original);
        additions.Duplicates.Add(copy);
        Prepare(original, copy);
        copy.transform.SetParent(parent, false);
        AddAll(copy.transform, PathOf(copy.transform));
        return copy;
    }

    private static T[] AllOnStages<T>()
        where T : Object
    {
        return Object.FindObjectsByType<T>(FindObjectsInactive.Include, FindObjectsSortMode.None);
    }

    private static string PathBelow(string path, Transform place)
    {
        return $"{path}.[{place.GetSiblingIndex()}]{place.name}";
    }

    private static string PathOf(Transform place)
    {
        if (place.parent == null)
        {
            return PathBelow(place.gameObject.scene.name, place);
        }
        return PathBelow(PathOf(place.parent), place);
    }

    // Its parts do not start before it has a place that is active.
    private static GameObject SleepingCopy(GameObject original)
    {
        var bed = new GameObject("AutoChartDuplicates");
        bed.SetActive(false);
        SceneManager.MoveGameObjectToScene(bed, original.scene);
        GameObject copy = Object.Instantiate(original, bed.transform, false);
        // It goes after the frame, when the copy has left it.
        Object.Destroy(bed);
        return copy;
    }

    // Unity copies only what its editor shows, not where the game has got to with a ring.
    private static void CopyState(TrackLaneRing ring, TrackLaneRing copy)
    {
        copy._transform = copy.transform;
        copy._positionOffset = ring._positionOffset;
        copy._prevRotZ = ring._prevRotZ;
        copy._rotZ = ring._rotZ;
        copy._destRotZ = ring._destRotZ;
        copy._rotationSpeed = ring._rotationSpeed;
        copy._prevPosZ = ring._prevPosZ;
        copy._posZ = ring._posZ;
        copy._destPosZ = ring._destPosZ;
        copy._moveSpeed = ring._moveSpeed;
    }

    // Whatever their container gives them, copies of lights belong to the manager of the original.
    private static void ShareManagers(GameObject original, GameObject copy)
    {
        LightWithIdMonoBehaviour[] lights = original.GetComponentsInChildren<LightWithIdMonoBehaviour>(true);
        LightWithIdMonoBehaviour[] lightCopies = copy.GetComponentsInChildren<LightWithIdMonoBehaviour>(true);
        for (int index = 0; index < Math.Min(lights.Length, lightCopies.Length); index++)
        {
            lightCopies[index]._lightManager = lights[index]._lightManager;
        }
        LightWithIds[] lists = original.GetComponentsInChildren<LightWithIds>(true);
        LightWithIds[] listCopies = copy.GetComponentsInChildren<LightWithIds>(true);
        for (int index = 0; index < Math.Min(lists.Length, listCopies.Length); index++)
        {
            listCopies[index]._lightManager = lists[index]._lightManager;
        }
    }

    // The copy of what spawns rings spawns its own.
    private static void RemoveSpawnedRings(GameObject copy)
    {
        IEnumerable<TrackLaneRing> spawned = copy.GetComponentsInChildren<TrackLaneRingsManager>(true)
            .Where(manager => manager._spawnAsChildren)
            .SelectMany(manager => manager.GetComponentsInChildren<TrackLaneRing>(true));
        foreach (TrackLaneRing ring in spawned.ToList())
        {
            Object.DestroyImmediate(ring.gameObject);
        }
    }

    private DiContainer ContainerOf(Scene scene)
    {
        return scene.GetRootGameObjects()
            .Select(root => root.GetComponentInChildren<SceneContext>(true))
            .Where(context => context != null && context.Container != null)
            .Select(context => context.Container)
            .Append(container)
            .First();
    }

    private void AddSceneIfStage(Scene scene)
    {
        if (!scene.isLoaded || !scene.name.Contains("Environment") || scene.name.Contains("Menu"))
        {
            return;
        }
        foreach (GameObject root in scene.GetRootGameObjects())
        {
            AddAll(root.transform, PathBelow(scene.name, root.transform));
        }
    }

    private void AddAll(Transform place, string path)
    {
        known.Add(place);
        objects.Add(place.gameObject);
        newPaths.Add(path);
        for (int index = 0; index < place.childCount; index++)
        {
            Transform child = place.GetChild(index);
            AddAll(child, PathBelow(path, child));
        }
    }

    private void Prepare(GameObject original, GameObject copy)
    {
        RemoveSpawnedRings(copy);
        ContainerOf(original.scene).InjectGameObject(copy);
        ShareManagers(original, copy);
        TrackLaneRing[] rings = original.GetComponentsInChildren<TrackLaneRing>(true);
        TrackLaneRing[] copies = copy.GetComponentsInChildren<TrackLaneRing>(true);
        if (rings.Length != copies.Length)
        {
            return;
        }
        for (int index = 0; index < rings.Length; index++)
        {
            CopyState(rings[index], copies[index]);
            JoinManager(rings[index], copies[index]);
        }
    }

    // The copy of a ring turns with the original.
    private void JoinManager(TrackLaneRing ring, TrackLaneRing copy)
    {
        TrackLaneRingsManager? manager = AllOnStages<TrackLaneRingsManager>()
            .FirstOrDefault(manager => manager._rings != null && manager._rings.Contains(ring));
        if (manager == null)
        {
            return;
        }
        if (!additions.UsualRings.ContainsKey(manager))
        {
            additions.UsualRings.Add(manager, manager._rings);
        }
        manager._rings = manager._rings.Append(copy).ToArray();
    }
}
