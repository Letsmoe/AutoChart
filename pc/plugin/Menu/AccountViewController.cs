using System;
using AutoChart.Game;
using AutoChart.Logic;
using HMUI;
using TMPro;
using UnityEngine;
using Zenject;

namespace AutoChart.Menu;

// The panel to the left: the player's account on the site, and what levels are made with.
internal sealed class AccountViewController : ViewController
{
    private static readonly Box PanelBox = new(0, -1, 96, 82);

    private ModServices services = null!;
    private MenuViewController menu = null!;
    private AccountPart? account;

    [Inject]
    public void Construct(ModServices services, MenuViewController menu)
    {
        this.services = services;
        this.menu = menu;
    }

    protected override void DidActivate(bool firstActivation, bool addedToHierarchy, bool screenSystemEnabling)
    {
        if (firstActivation)
        {
            Build();
        }
        account?.Show();
    }

    protected override void OnDestroy()
    {
        if (account != null)
        {
            services.Account.Changed -= account.Show;
        }
        base.OnDestroy();
    }

    private void Update()
    {
        account?.ShowProgress();
    }

    private void Build()
    {
        Widgets.AddBackground(transform, PanelBox);
        account = new AccountPart(transform, services);
        services.Account.Changed += account.Show;
        _ = new LevelOptionsPart(transform, services, menu.ForgetNotice);
    }
}

internal sealed class AccountPart
{
    private const float HeadingFontSize = 5.5f;
    private const float LineFontSize = 4;
    private const float AddressFontSize = 5;
    private const float CodeFontSize = 11;

    private static readonly Box HeadingBox = new(0, 33, 84, 8);
    private static readonly Box FirstLineBox = new(0, 24, 88, 7);
    private static readonly Box SecondLineBox = new(0, 18, 88, 7);
    private static readonly Box SignInBox = new(0, 9, 36, 8);
    private static readonly Box CodeHintBox = new(0, 27, 88, 6);
    private static readonly Box AddressBox = new(0, 21.5f, 88, 7);
    private static readonly Box CodeBox = new(0, 13, 88, 12);
    private static readonly Box CancelBox = new(0, 3, 36, 8);
    private static readonly Box DownloadBox = new(0, 24.5f, 86, 7);
    private static readonly Box UploadBox = new(0, 17, 86, 7);
    private static readonly Box SignOutBox = new(-26, 9, 32, 8);
    private static readonly Box LeaderboardBox = new(18, 9, 54, 8);
    private static readonly Box StatusBox = new(0, 1.5f, 90, 8);

    private readonly Account account;
    private readonly ScoreReports reports;
    private readonly GeneratorDescription description;
    private readonly GameObject signedOutPart;
    private readonly GameObject codePart;
    private readonly GameObject signedInPart;
    private readonly TextMeshProUGUI headingText;
    private readonly TextMeshProUGUI codeText;
    private readonly TextMeshProUGUI leaderboardText;
    private readonly TextMeshProUGUI statusText;

    public AccountPart(Transform root, ModServices services)
    {
        account = services.Account;
        reports = services.Reports;
        description = services.Description;
        headingText = Widgets.AddText(root, HeadingFontSize, HeadingBox, Palette.Active);
        signedOutPart = Widgets.AddPart(root, "SignedOut");
        BuildSignedOut(signedOutPart.transform);
        codePart = Widgets.AddPart(root, "Code");
        codeText = BuildCode(codePart.transform);
        signedInPart = Widgets.AddPart(root, "SignedIn");
        leaderboardText = BuildSignedIn(signedInPart.transform);
        statusText = Widgets.AddText(root, CardLayout.StatusFontSize, StatusBox, Palette.Muted);
    }

    public void Show()
    {
        headingText.text = "Your account";
        if (account.IsSignedIn)
        {
            headingText.text = account.Name;
        }
        signedInPart.SetActive(account.IsSignedIn);
        codePart.SetActive(!account.IsSignedIn && account.IsSigningIn);
        signedOutPart.SetActive(!account.IsSignedIn && !account.IsSigningIn);
        codeText.text = SiteTexts.Code(account.Code);
        ShowProgress();
    }

    public void ShowProgress()
    {
        ShowText(statusText, account.StatusText);
        ShowText(leaderboardText, reports.StatusText);
    }

    private static void ShowText(TMP_Text label, string text)
    {
        if (label.text != text)
        {
            label.text = text;
        }
    }

    private void BuildSignedOut(Transform root)
    {
        Widgets.AddText(root, LineFontSize, FirstLineBox, Palette.Active, "Keep your songs and levels");
        Widgets.AddText(root, LineFontSize, SecondLineBox, Palette.Active, "on " + description.SiteName);
        Widgets.AddSmallButton(root, "Sign in", SignInBox, account.SignIn);
    }

    private TextMeshProUGUI BuildCode(Transform root)
    {
        Widgets.AddText(root, LineFontSize, CodeHintBox, Palette.Active, "Enter this code on your phone or PC at");
        Widgets.AddText(root, AddressFontSize, AddressBox, Palette.Cyan, description.AccountPage);
        TextMeshProUGUI code = Widgets.AddText(root, CodeFontSize, CodeBox, Palette.Active);
        Widgets.AddSmallButton(root, "Cancel", CancelBox, account.CancelSignIn);
        return code;
    }

    private TextMeshProUGUI BuildSignedIn(Transform root)
    {
        Widgets.AddToggle(root, "Download songs and levels", account.IsDownloading, DownloadBox, account.SetDownloading);
        Widgets.AddToggle(root, "Save songs and levels to account", account.IsUploading, UploadBox, account.SetUploading);
        Widgets.AddSmallButton(root, "Sign out", SignOutBox, account.SignOut);
        return Widgets.AddText(root, CardLayout.StatusFontSize, LeaderboardBox, Palette.Muted);
    }
}
