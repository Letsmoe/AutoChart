using System;
using System.Collections.Generic;
using System.IO;
using System.Linq;
using System.Reflection;
using System.Runtime.CompilerServices;

namespace AutoChart.RuntimeCheck;

// Compiles every method of the plugin, which fails for whatever the game or its mods don't have.
internal static class PluginLinks
{
    private const BindingFlags Everything = BindingFlags.Public | BindingFlags.NonPublic | BindingFlags.Static | BindingFlags.Instance
        | BindingFlags.DeclaredOnly;

    public static void FindAssembliesIn(string[] folders)
    {
        AppDomain.CurrentDomain.AssemblyResolve += (_, request) =>
        {
            string name = new AssemblyName(request.Name).Name + ".dll";
            string? file = folders.Select(folder => Path.Combine(folder, name)).FirstOrDefault(File.Exists);
            if (file == null)
            {
                return null;
            }
            return Assembly.LoadFrom(file);
        };
    }

    public static IReadOnlyList<string> FindProblems(string pluginFile, out int methodCount)
    {
        Assembly plugin = Assembly.LoadFrom(pluginFile);
        List<MethodBase> methods = plugin.GetTypes().Where(type => !type.ContainsGenericParameters).SelectMany(MethodsOf).ToList();
        methodCount = methods.Count;
        return methods.Select(ProblemOf).OfType<string>().ToList();
    }

    // Mono looks for a library beside the assembly that calls it first, so this only counts from within the plugin's own file.
    public static void LoadGenerator(string pluginFile, string folder)
    {
        Type library = Assembly.LoadFrom(pluginFile).GetType("AutoChart.Native.NativeLibrary", true);
        library.GetMethod("Load")!.Invoke(null, [folder]);
    }

    // Most of the game's types are in no namespace. Where a type of the plugin has the same name, the compiler takes the game's.
    public static IReadOnlyList<string> FindNamesOfTheGame(string pluginFile)
    {
        Assembly plugin = Assembly.LoadFrom(pluginFile);
        IEnumerable<Type> others = plugin.GetReferencedAssemblies().SelectMany(name => TypesOf(Assembly.Load(name)));
        var taken = new HashSet<string>(others.Where(type => string.IsNullOrEmpty(type.Namespace) && !type.IsNested).Select(type => type.Name));
        return plugin.GetTypes().Where(type => type.Namespace?.StartsWith("AutoChart") == true && !type.IsNested)
            .Select(type => type.Name).Where(taken.Contains).ToList();
    }

    private static IEnumerable<Type> TypesOf(Assembly assembly)
    {
        try
        {
            return assembly.GetTypes();
        }
        catch (ReflectionTypeLoadException problem)
        {
            return problem.Types.OfType<Type>();
        }
    }

    private static IEnumerable<MethodBase> MethodsOf(Type type)
    {
        IEnumerable<MethodBase> methods = type.GetMethods(Everything);
        return methods.Concat(type.GetConstructors(Everything)).Where(method => !method.IsAbstract && !method.ContainsGenericParameters);
    }

    private static string? ProblemOf(MethodBase method)
    {
        try
        {
            RuntimeHelpers.PrepareMethod(method.MethodHandle);
            return null;
        }
        catch (Exception problem)
        {
            return $"{method.DeclaringType}.{method.Name}: {problem.Message}";
        }
    }
}
