using System;
using System.Collections.Generic;
using System.Linq;
using BeatSaberMarkupLanguage;
using BeatSaberMarkupLanguage.Components;
using BeatSaberMarkupLanguage.Components.Settings;
using BeatSaberMarkupLanguage.Parser;
using BeatSaberMarkupLanguage.Tags;
using BeatSaberMarkupLanguage.Tags.Settings;
using HMUI;
using IPA.Utilities;
using TMPro;
using UnityEngine;
using UnityEngine.UI;

namespace AutoChart.Menu;

// Position of an element's centre relative to the panel's centre, and its size, in canvas units.
// The panel is about 160 wide; the title bar covers it above y = 34.
internal readonly struct Box
{
    public Box(float x, float y, float width, float height)
    {
        Position = new Vector2(x, y);
        Size = new Vector2(width, height);
    }

    public Vector2 Position { get; }

    public Vector2 Size { get; }

    public Box MovedBy(float x, float y)
    {
        return new Box(Position.x + x, Position.y + y, Size.x, Size.y);
    }

    public Box NarrowedBy(float width)
    {
        return new Box(Position.x, Position.y, Size.x - width, Size.y);
    }

    // Grows on both sides, so that the centre stays.
    public Box AtLeastAsHighAs(float height)
    {
        return new Box(Position.x, Position.y, Size.x, Math.Max(Size.y, height));
    }
}

internal static class Palette
{
    public static readonly Color Active = Color.white;
    public static readonly Color Muted = new(0.65f, 0.7f, 0.78f);
    // The logo's colours.
    public static readonly Color Pink = new(1, 0.18f, 0.49f);
    public static readonly Color Cyan = new(0.18f, 0.84f, 1);
    public static readonly Color Track = new(1, 1, 1, 0.12f);
}

// What the pages of the mod's menu are built from.
internal static class Widgets
{
    // Of the game's font, in font sizes, with some room. With an ellipsis, a line that is higher than its box is not drawn
    // at all.
    private const float LineHeight = 1.6f;

    private static readonly TextTag TextTag = new();
    private static readonly ImageTag ImageTag = new();
    private static readonly ButtonTag ButtonTag = new();
    private static readonly PrimaryButtonTag PrimaryButtonTag = new();
    private static readonly TextSegmentedControlTag SegmentsTag = new();
    private static readonly ToggleSettingTag ToggleTag = new();
    private static readonly SliderSettingTag SliderTag = new();
    private static readonly StringSettingTag StringTag = new();
    private static readonly ClickableTextTag ClickableTextTag = new();
    private static readonly ModalColorPickerTag ColorPickerTag = new();

    public static void Place(Component element, Box box)
    {
        var transform = (RectTransform)element.transform;
        transform.anchorMin = new Vector2(0.5f, 0.5f);
        transform.anchorMax = new Vector2(0.5f, 0.5f);
        transform.pivot = new Vector2(0.5f, 0.5f);
        transform.anchoredPosition = box.Position;
        transform.sizeDelta = box.Size;
    }

    public static TextMeshProUGUI AddText(Transform root, float fontSize, Box box, Color color, string text = "")
    {
        var label = TextTag.CreateObject(root).GetComponent<TextMeshProUGUI>();
        Place(label, box.AtLeastAsHighAs(fontSize * LineHeight));
        // Texts may reach over buttons.
        label.raycastTarget = false;
        label.text = text;
        label.fontSize = fontSize;
        label.color = color;
        label.alignment = TextAlignmentOptions.Center;
        label.overflowMode = TextOverflowModes.Ellipsis;
        // Names of songs are not markup.
        label.richText = false;
        return label;
    }

    public static ClickableText AddClickableText(Transform root, string text, float fontSize, Box box, Action onClick)
    {
        var label = ClickableTextTag.CreateObject(root).GetComponent<ClickableText>();
        Place(label, box);
        label.text = text;
        label.fontSize = fontSize;
        label.alignment = TextAlignmentOptions.Center;
        label.OnClickEvent += _ => onClick();
        return label;
    }

    // A text that opens the picker with the colour of that moment.
    public static void AddColorPicker(Transform root, string text, float fontSize, Box box, Func<Color> current, Action<Color> onChosen)
    {
        var picker = ColorPickerTag.CreateObject(root).GetComponent<ModalColorPicker>();
        picker.DoneEvent += onChosen;
        AddClickableText(root, text, fontSize, box, () =>
        {
            picker.CurrentColor = current();
            picker.ModalView.Show(true);
        });
    }

    public static ImageView AddImage(Transform root, Sprite sprite, Box box, Color color)
    {
        var image = ImageTag.CreateObject(root).GetComponent<ImageView>();
        Place(image, box);
        image.sprite = sprite;
        image.color = color;
        return image;
    }

    public static Button AddMainButton(Transform root, string text, Box box, Action onClick)
    {
        Button button = AddButton(PrimaryButtonTag, root, text, box, onClick);
        LabelOf(button).fontSize = 5.5f;
        return button;
    }

    // Also of a switch or a text field.
    public static TextMeshProUGUI LabelOf(Component element)
    {
        return element.GetComponent<ExternalComponents>().Get<TextMeshProUGUI>();
    }

    public static Button AddSmallButton(Transform root, string text, Box box, Action onClick)
    {
        return AddButton(ButtonTag, root, text, box, onClick);
    }

    // A group that is shown and hidden together. Shows its children where they would be on the panel itself.
    public static GameObject AddPart(Transform root, string name)
    {
        var part = new GameObject(name, typeof(RectTransform)) { layer = root.gameObject.layer };
        part.transform.SetParent(root, false);
        Place(part.transform, new Box(0, 0, 0, 0));
        return part;
    }

    // The rounded panel that the text of a card stands on.
    public static ImageView AddBackground(Transform root, Box box)
    {
        GameObject background = AddPart(root, "AutoChartBackground");
        Place(background.transform, box);
        var shape = background.AddComponent<Backgroundable>();
        shape.ApplyBackground("round-rect-panel");
        return (ImageView)shape.Background;
    }

    // A rounded surface on that panel, which lets clicks through.
    public static ImageView AddTile(Transform root, Box box, Color color)
    {
        ImageView tile = AddBackground(root, box);
        tile.raycastTarget = false;
        tile.gradient = false;
        tile.color = color;
        return tile;
    }

    // In the game's font size unless another one is given.
    public static TextSegmentedControl AddSegments(Transform root, IEnumerable<string> names, int selected, Box box,
        Action<int> onSelected, float? fontSize = null)
    {
        var control = SegmentsTag.CreateObject(root).GetComponent<TextSegmentedControl>();
        Place(control, box);
        // Only read when the texts are set.
        if (fontSize != null)
        {
            control.SetField("_fontSize", fontSize.Value);
        }
        control.SetTexts(names.ToList());
        control.SelectCellWithNumber(selected);
        control.didSelectCellEvent += (_, index) => onSelected(index);
        return control;
    }

    // Shows only the chosen name until it is opened.
    public static DropDownListSetting AddSelect(Transform root, string label, IReadOnlyList<string> names, int selected, Box box,
        Action<int> onSelected)
    {
        // Its template goes away when the game restarts its menus.
        var tag = new DropdownListSettingTag();
        tag.Initialize();
        var select = tag.CreateObject(root).GetComponent<DropDownListSetting>();
        Place(select.transform.parent, box);
        LabelOf(select).text = label;
        select.Values = names.ToList();
        select.Setup();
        select.Value = names[selected];
        select.Dropdown.didSelectCellWithIdxEvent += (_, index) => onSelected(index);
        return select;
    }

    public static ToggleSetting AddToggle(Transform root, string text, bool isOn, Box box, Action<bool> onChange)
    {
        var toggle = ToggleTag.CreateObject(root).GetComponent<ToggleSetting>();
        Place(toggle, box);
        toggle.Text = text;
        toggle.Value = isOn;
        toggle.Toggle.onValueChanged.AddListener(value => onChange(value));
        return toggle;
    }

    // Fills the box and has the text of its value on it.
    public static SliderSetting AddSlider(Transform root, double least, double most, double step, double value, Box box,
        Func<double, string> textOf, Action<double> onChange)
    {
        var setting = SliderTag.CreateObject(root).GetComponent<SliderSetting>();
        Place(setting, box);
        LabelOf(setting).text = "";
        setting.ShowButtons = true;
        setting.Increments = (float)step;
        setting.Slider.minValue = (float)least;
        setting.Slider.maxValue = (float)most;
        Func<float, string> formatter = shown => textOf(shown);
        setting.Formatter = new BSMLAction(formatter.Target, formatter.Method);
        setting.Setup();
        ((RectTransform)setting.Slider.transform).sizeDelta = new Vector2(box.Size.x, 0);
        setting.Value = (float)value;
        // BSML's own event leaves out the value that was chosen last, even if another one was set since.
        setting.Slider.valueDidChangeEvent += (_, chosen) => onChange(chosen);
        return setting;
    }

    public static StringSetting AddTextField(Transform root, string label, Box box, Action<string> onChange)
    {
        var field = StringTag.CreateObject(root).GetComponent<StringSetting>();
        Place(field, box);
        LabelOf(field).text = label;
        field.Setup();
        field.Text = "";
        field.ModalKeyboard.Keyboard.EnterPressed += onChange;
        return field;
    }

    // Colours that depend on the state of the button belong to the prefab.
    private static Button AddButton(ButtonTag tag, Transform root, string text, Box box, Action onClick)
    {
        var button = tag.CreateObject(root).GetComponent<Button>();
        // It would undo the size.
        button.GetComponent<ContentSizeFitter>().enabled = false;
        Place(button, box);
        LabelOf(button).text = text;
        button.onClick.AddListener(() => onClick());
        return button;
    }
}

// One of several choices, on a rounded surface that is blue once it is chosen.
internal sealed class ChoiceTile
{
    private static readonly Color UsualColor = new(1, 1, 1, 0.07f);
    private static readonly Color ChosenColor = new(0, 0.55f, 1, 0.75f);

    private readonly ImageView tile;

    public ChoiceTile(Transform root, string text, float fontSize, Box box, Action onClick)
    {
        tile = AddSurface(root, box);
        Label = Widgets.AddClickableText(root, text, fontSize, box, onClick);
        Label.HighlightColor = Palette.Cyan;
        // Names come from the site and are not markup.
        Label.richText = false;
        SetChosen(false);
    }

    public ClickableText Label { get; }

    // The same surface without a choice on it.
    public static ImageView AddSurface(Transform root, Box box)
    {
        return Widgets.AddTile(root, box, UsualColor);
    }

    public void SetChosen(bool isChosen)
    {
        tile.color = UsualColor;
        Label.DefaultColor = Palette.Muted;
        if (isChosen)
        {
            tile.color = ChosenColor;
            Label.DefaultColor = Palette.Active;
        }
    }

    public void SetShown(bool isShown)
    {
        tile.gameObject.SetActive(isShown);
        Label.gameObject.SetActive(isShown);
    }
}

internal sealed class ProgressBar
{
    private readonly Box box;
    private readonly ImageView fill;

    public ProgressBar(Transform root, Box box)
    {
        this.box = box;
        Sprite whitePixel = Utilities.ImageResources.WhitePixel;
        Widgets.AddImage(root, whitePixel, box, Palette.Track);
        fill = Widgets.AddImage(root, whitePixel, box, Palette.Active);
        fill.gradient = true;
        fill.color0 = Palette.Pink;
        fill.color1 = Palette.Cyan;
    }

    public void Show(float fraction)
    {
        float width = box.Size.x * Mathf.Clamp01(fraction);
        float left = box.Position.x - (box.Size.x / 2);
        Widgets.Place(fill, new Box(left + (width / 2), box.Position.y, width, box.Size.y));
    }
}
