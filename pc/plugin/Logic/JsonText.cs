using System.IO;
using Newtonsoft.Json;
using Newtonsoft.Json.Linq;

namespace AutoChart.Logic;

public static class JsonText
{
    // Keeps texts that look like dates as they are.
    public static JObject Parse(string text)
    {
        using var reader = new JsonTextReader(new StringReader(text)) { DateParseHandling = DateParseHandling.None };
        return JObject.Load(reader);
    }

    public static string TextOf(JToken? value)
    {
        if (value == null || value.Type != JTokenType.String)
        {
            return "";
        }
        return value.Value<string>()!;
    }
}
