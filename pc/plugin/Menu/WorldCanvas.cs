using HMUI;
using UnityEngine;

namespace AutoChart.Menu;

// A surface for texts that stands freely in the room.
internal static class WorldCanvas
{
    // The scale is metres for each canvas unit. Without a parent it belongs to the active scene.
    public static Transform Create(string name, Transform? parent, float scale)
    {
        var surface = new GameObject(name, typeof(Canvas), typeof(CurvedCanvasSettings))
        {
            layer = LayerMask.NameToLayer("UI"),
        };
        surface.transform.SetParent(parent, false);
        surface.transform.localScale = new Vector3(scale, scale, scale);
        var canvas = surface.GetComponent<Canvas>();
        canvas.renderMode = RenderMode.WorldSpace;
        // Texts are drawn with them.
        canvas.additionalShaderChannels = AdditionalCanvasShaderChannels.TexCoord1 | AdditionalCanvasShaderChannels.TexCoord2;
        surface.GetComponent<CurvedCanvasSettings>().SetRadius(0);
        return surface.transform;
    }
}
