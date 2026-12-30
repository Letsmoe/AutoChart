using System;
using System.Collections.Generic;
using System.Linq;
using AutoChart.Logic;
using AutoChart.Native;

namespace AutoChart.Plays;

// Changes what the game has read of a level into its accessible version.
internal static class BeatmapAdapter
{
    private const int AnyDirection = (int)NoteCutDirection.Any;

    // A changed copy. The given data stays as it is.
    public static IReadonlyBeatmapData Adapt(BeatmapData data, AccessibleOptions options, BeatmapDifficulty difficulty)
    {
        List<LevelObject?> objects = data.allBeatmapDataItems.Select(ObjectOf).ToList();
        LevelObject[] metObjects = objects.OfType<LevelObject>().ToArray();
        var adapted = new Queue<AdaptedObject>(NativeLevelAdapter.Adapt(metObjects, options.ToString(), difficulty.SerializedName()));
        // The game hands over a copy of every item, in the order of allBeatmapDataItems.
        var remaining = new Queue<LevelObject?>(objects);
        return data.GetFilteredCopy(item =>
        {
            if (remaining.Dequeue() == null)
            {
                return item;
            }
            return Changed(item, adapted.Dequeue());
        });
    }

    // Null for what is not an object that the player meets.
    private static LevelObject? ObjectOf(BeatmapDataItem item)
    {
        return item switch
        {
            NoteData note => ObjectOf(note),
            SliderData slider => ObjectOf(slider),
            ObstacleData wall => ObjectOf(wall),
            _ => null,
        };
    }

    private static LevelObject? ObjectOf(NoteData note)
    {
        var levelObject = new LevelObject
        {
            Kind = LevelObjectKind.Note,
            Seconds = note.time,
            Beat = note.beat,
            Hand = HandOf(note.colorType),
            Column = note.lineIndex,
            Row = (int)note.noteLineLayer,
            Direction = DirectionOf(note.cutDirection),
        };
        if (note.gameplayType == NoteData.GameplayType.Bomb)
        {
            levelObject.Kind = LevelObjectKind.Bomb;
            return levelObject;
        }
        if (note.colorType == ColorType.None)
        {
            return null;
        }
        return levelObject;
    }

    private static LevelObject ObjectOf(SliderData slider)
    {
        LevelObjectKind kind = LevelObjectKind.Arc;
        if (slider.sliderType == SliderData.Type.Burst)
        {
            kind = LevelObjectKind.Chain;
        }
        return new LevelObject
        {
            Kind = kind,
            Seconds = slider.time,
            EndSeconds = slider.tailTime,
            Hand = HandOf(slider.colorType),
            Column = slider.headLineIndex,
            Row = (int)slider.headLineLayer,
            Direction = DirectionOf(slider.headCutDirection),
            TailColumn = slider.tailLineIndex,
            TailRow = (int)slider.tailLineLayer,
            TailDirection = DirectionOf(slider.tailCutDirection),
        };
    }

    private static LevelObject ObjectOf(ObstacleData wall)
    {
        return new LevelObject
        {
            Kind = LevelObjectKind.Wall,
            Seconds = wall.time,
            EndSeconds = (double)wall.time + wall.duration,
            Column = wall.lineIndex,
            Row = (int)wall.lineLayer,
            Width = wall.width,
            Height = wall.height,
        };
    }

    private static int HandOf(ColorType color)
    {
        return Convert.ToInt32(color != ColorType.ColorA);
    }

    private static ColorType ColorOf(int hand)
    {
        if (hand == 0)
        {
            return ColorType.ColorA;
        }
        return ColorType.ColorB;
    }

    private static int DirectionOf(NoteCutDirection direction)
    {
        int number = (int)direction;
        if (number < 0 || number > AnyDirection)
        {
            return AnyDirection;
        }
        return number;
    }

    // The same item, or null to take it out of the level.
    private static BeatmapDataItem? Changed(BeatmapDataItem item, AdaptedObject adapted)
    {
        if (adapted.IsKept == 0)
        {
            return null;
        }
        if (adapted.IsChanged == 0)
        {
            return item;
        }
        if (item is NoteData note)
        {
            Change(note, in adapted);
        }
        if (item is SliderData slider)
        {
            Change(slider, in adapted);
        }
        return item;
    }

    private static void Change(NoteData note, in AdaptedObject adapted)
    {
        ColorType color = ColorOf(adapted.Hand);
        note.colorType = color;
        note.subtypeIdentifier = NoteData.SubtypeIdentifier(color);
        Place(note, in adapted);
        note.beforeJumpNoteLineLayer = (NoteLineLayer)adapted.JumpLayer;
        note.timeToPrevColorNote = (float)adapted.SecondsSinceLast;
        note.timeToNextColorNote = (float)adapted.SecondsToNext;
        note.gameplayType = NoteData.GameplayType.Normal;
        if (adapted.IsChainHead != 0)
        {
            note.gameplayType = NoteData.GameplayType.BurstSliderHead;
        }
        note.scoringType = ScoringTypeOf(in adapted);
        note.isArcHead = adapted.IsArcHead != 0;
        note.isArcTail = adapted.IsArcTail != 0;
    }

    private static void Place(NoteData note, in AdaptedObject adapted)
    {
        bool isMoved = note.lineIndex != adapted.Column || (int)note.noteLineLayer != adapted.Row;
        note.lineIndex = adapted.Column;
        note.noteLineLayer = (NoteLineLayer)adapted.Row;
        if (isMoved)
        {
            note.ResetNoteFlip();
        }
        if (DirectionOf(note.cutDirection) == adapted.Direction)
        {
            return;
        }
        note.cutDirection = (NoteCutDirection)adapted.Direction;
        note.cutDirectionAngleOffset = 0;
    }

    private static NoteData.ScoringType ScoringTypeOf(in AdaptedObject adapted)
    {
        return (adapted.IsChainHead != 0, adapted.IsArcHead != 0, adapted.IsArcTail != 0) switch
        {
            (true, true, true) => NoteData.ScoringType.ChainHeadArcHeadArcTail,
            (true, true, false) => NoteData.ScoringType.ChainHeadArcHead,
            (true, false, true) => NoteData.ScoringType.ChainHeadArcTail,
            (true, false, false) => NoteData.ScoringType.ChainHead,
            (false, true, true) => NoteData.ScoringType.ArcHeadArcTail,
            (false, true, false) => NoteData.ScoringType.ArcHead,
            (false, false, true) => NoteData.ScoringType.ArcTail,
            (false, false, false) => NoteData.ScoringType.Normal,
        };
    }

    private static void Change(SliderData slider, in AdaptedObject adapted)
    {
        ColorType color = ColorOf(adapted.Hand);
        slider.colorType = color;
        slider.subtypeIdentifier = SliderData.SubtypeIdentifier(color);
        slider.headLineIndex = adapted.Column;
        slider.headLineLayer = (NoteLineLayer)adapted.Row;
        slider.headBeforeJumpLineLayer = NoteLineLayer.Base;
        slider.headCutDirection = (NoteCutDirection)adapted.Direction;
        slider.headCutDirectionAngleOffset = 0;
        slider.tailLineIndex = adapted.TailColumn;
        slider.tailLineLayer = (NoteLineLayer)adapted.TailRow;
        slider.tailBeforeJumpLineLayer = NoteLineLayer.Base;
        slider.tailCutDirection = (NoteCutDirection)adapted.TailDirection;
        slider.tailCutDirectionAngleOffset = 0;
    }
}
