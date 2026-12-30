using System;
using System.Collections.Generic;
using System.Linq;
using AutoChart.Game;
using AutoChart.Logic;
using UnityEngine;
using Zenject;
using Logger = IPA.Logging.Logger;

namespace AutoChart.Sabers;

// Puts the chosen saber into the player's hands in the menu.
internal sealed class MenuSabers : IInitializable, ITickable, IDisposable
{
    private const float SecondsBetweenTries = 1;

    private readonly SaberLibrary library;
    private readonly ModFolders folders;
    private readonly Logger logger;
    // The game's handles, to be shown again without a saber.
    private readonly List<Renderer> hidden = new();
    private SaberPair? pair;
    private SaberChoice shown = SaberChoice.Game;
    // Until the menu's hands are there.
    private bool isWaitingForHands;
    private float nextTryAt;

    public MenuSabers(ModServices services, Logger logger)
    {
        library = services.Sabers;
        folders = services.Folders;
        this.logger = logger;
    }

    public void Initialize()
    {
        library.Chosen += Show;
        isWaitingForHands = true;
    }

    public void Tick()
    {
        if (isWaitingForHands && Time.unscaledTime >= nextTryAt)
        {
            Show();
        }
        if (pair != null && pair.IsAlive && pair.Left.Transform.gameObject.activeInHierarchy)
        {
            pair.Left.Follow();
            pair.Right.Follow();
        }
    }

    public void Dispose()
    {
        library.Chosen -= Show;
        Release();
    }

    // Null while the menu is not there.
    private static MenuPlayerController? FindPlayer()
    {
        return Resources.FindObjectsOfTypeAll<MenuPlayerController>()
            .FirstOrDefault(player => player.leftController != null && player.rightController != null
                && player.gameObject.activeInHierarchy);
    }

    // The pointer and its cursor move from hand to hand below the same controllers.
    private static bool IsPointer(Renderer renderer)
    {
        Material material = renderer.sharedMaterial;
        if (material == null || renderer.name.Contains("Pointer") || renderer.name.Contains("Cursor"))
        {
            return true;
        }
        return material.shader.name.Contains("Pointer");
    }

    private static Transform HandOf(VRController controller)
    {
        if (controller.viewAnchorTransform != null)
        {
            return controller.viewAnchorTransform;
        }
        return controller.transform;
    }

    private void Show()
    {
        nextTryAt = Time.unscaledTime + SecondsBetweenTries;
        try
        {
            HoldChosen();
        }
        catch (Exception failure)
        {
            isWaitingForHands = false;
            logger.Error("The menu shows no saber");
            logger.Error(failure);
        }
    }

    // The game's own sabers, and those a level chooses, are not in the menu.
    private void HoldChosen()
    {
        ShelfContent shelf = library.Shelf;
        bool isShown = pair != null && pair.IsAlive && shown.IsSame(shelf.Choice);
        if (!isShown)
        {
            Release();
            Hold(shelf.Choice);
        }
        SaberColors colors = shelf.UsualColors;
        if (shelf.Colors != null)
        {
            colors = shelf.Colors;
        }
        pair?.SetColors(colors);
    }

    private void Hold(SaberChoice choice)
    {
        MenuPlayerController? player = FindPlayer();
        isWaitingForHands = player == null;
        if (player == null)
        {
            return;
        }
        shown = choice;
        Transform left = HandOf(player.leftController);
        Transform right = HandOf(player.rightController);
        List<Renderer> handles = HandlesOf(player.leftController).Concat(HandlesOf(player.rightController)).ToList();
        pair = SaberPair.Open(folders.Sabers, choice, GlowLook.OfMenu(left.gameObject.layer), left, right);
        if (pair == null)
        {
            return;
        }
        foreach (Renderer handle in handles)
        {
            handle.enabled = false;
            hidden.Add(handle);
        }
    }

    private static IEnumerable<Renderer> HandlesOf(VRController controller)
    {
        return controller.GetComponentsInChildren<Renderer>(true).Where(renderer => renderer.enabled && !IsPointer(renderer));
    }

    private void Release()
    {
        pair?.Dispose();
        pair = null;
        foreach (Renderer handle in hidden.Where(handle => handle != null))
        {
            handle.enabled = true;
        }
        hidden.Clear();
    }
}
