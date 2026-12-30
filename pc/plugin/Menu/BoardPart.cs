using System;
using System.Collections.Generic;
using AutoChart.Game;
using AutoChart.Logic;
using HMUI;
using TMPro;
using UnityEngine;

namespace AutoChart.Menu;

// The best scores, in place of the level's card.
internal sealed class BoardPart
{
    private const int LineCount = 9;
    private const float LineHeight = 4.5f;

    private static readonly Box TitleBox = new(37, 27, 62, 9);
    private static readonly Box StateBox = new(37, 20.5f, 62, 8);
    private static readonly Box FirstPlayerBox = new(21, 14, 30, 7);
    private static readonly Box FirstScoreBox = new(53, 14, 32, 7);
    private static readonly Box ScopeBox = new(37, -27.5f, 46, 5.5f);
    private static readonly Box BackBox = new(37, -34.5f, 26, 6.5f);

    private readonly LevelBoards boards;
    private readonly Account account;
    private readonly TextMeshProUGUI[] players = new TextMeshProUGUI[LineCount];
    private readonly TextMeshProUGUI[] scores = new TextMeshProUGUI[LineCount];
    // Kept for the next leaderboard.
    private bool isFriendsChosen;
    private GameObject part = null!;
    private TextMeshProUGUI titleText = null!;
    private TextMeshProUGUI stateText = null!;
    private TextSegmentedControl scope = null!;

    public BoardPart(ModServices services)
    {
        boards = services.Boards;
        account = services.Account;
    }

    public bool IsAmongFriends => isFriendsChosen && account.IsSignedIn;

    public void Build(Transform root, Action onScopeChosen, Action onBack)
    {
        part = Widgets.AddPart(root, "Board");
        titleText = Widgets.AddText(part.transform, CardLayout.ArtistFontSize, TitleBox, Palette.Active);
        stateText = Widgets.AddText(part.transform, CardLayout.StatusFontSize, StateBox, Palette.Muted);
        for (int line = 0; line < LineCount; line++)
        {
            players[line] = AddLine(FirstPlayerBox, line, TextAlignmentOptions.Left);
            scores[line] = AddLine(FirstScoreBox, line, TextAlignmentOptions.Right);
        }
        scope = Widgets.AddSegments(part.transform, new[] { "Everyone", "Friends" }, Convert.ToInt32(isFriendsChosen), ScopeBox,
            choice =>
            {
                isFriendsChosen = choice == 1;
                onScopeChosen();
            });
        Widgets.AddSmallButton(part.transform, "Back", BackBox, onBack);
    }

    public void SetActive(bool isActive)
    {
        part.SetActive(isActive);
    }

    public void Show(string title, string difficulty)
    {
        scope.gameObject.SetActive(account.IsSignedIn);
        titleText.text = title;
        stateText.text = SiteTexts.BoardState(boards.Board, boards.Failure, difficulty, IsAmongFriends);
        IReadOnlyList<BoardPlace> places = Array.Empty<BoardPlace>();
        if (boards.Board != null)
        {
            places = boards.Board.PlacesFor(LineCount);
        }
        for (int line = 0; line < LineCount; line++)
        {
            ShowLine(line, places);
        }
    }

    private void ShowLine(int line, IReadOnlyList<BoardPlace> places)
    {
        if (line >= places.Count)
        {
            players[line].text = "";
            scores[line].text = "";
            return;
        }
        Color color = Palette.Muted;
        if (places[line].Place == boards.Board!.Own?.Place)
        {
            color = Palette.Cyan;
        }
        players[line].text = places[line].Player;
        players[line].color = color;
        scores[line].text = places[line].Score;
        scores[line].color = color;
    }

    private TextMeshProUGUI AddLine(Box first, int line, TextAlignmentOptions alignment)
    {
        Box box = first.MovedBy(0, -LineHeight * line);
        TextMeshProUGUI text = Widgets.AddText(part.transform, LevelCardLayout.SmallFontSize, box, Palette.Muted);
        text.alignment = alignment;
        return text;
    }
}
