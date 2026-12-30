using System;
using AutoChart.Logic;
using UnityEngine;
using Zenject;
using Object = UnityEngine.Object;

namespace AutoChart.Game;

// Plays the beginning of a song with the player the game's own level list uses.
internal sealed class PreviewPlayer : IInitializable, IDisposable
{
    // What the game takes off custom songs, whose loudness it does not know.
    private const float LoudnessCorrectionDecibels = -5;

    private readonly PreviewLoader loader;
    private readonly SongPreviewPlayer player;

    public PreviewPlayer(ModServices services, SongPreviewPlayer player)
    {
        loader = services.Preview;
        this.player = player;
    }

    public void Initialize()
    {
        loader.Loaded += PlaySound;
    }

    public void Dispose()
    {
        loader.Loaded -= PlaySound;
    }

    public void Play(string song)
    {
        loader.Load(song);
    }

    public void Stop()
    {
        loader.Stop();
        // While a level starts the player is switched off, and the menu music must stay off with it.
        if (player.isActiveAndEnabled)
        {
            player.CrossfadeToDefault();
        }
    }

    private void PlaySound(PreviewSound sound)
    {
        int sampleCount = sound.Samples.Length / PreviewLoader.ChannelCount;
        AudioClip clip = AudioClip.Create("AutoChartPreview", sampleCount, PreviewLoader.ChannelCount, sound.SampleRate, false);
        clip.SetData(sound.Samples, 0);
        float duration = (float)sampleCount / sound.SampleRate;
        player.CrossfadeTo(clip, LoudnessCorrectionDecibels, 0, duration, () => Object.Destroy(clip));
    }
}
