using System;
using System.Collections;
using System.Collections.Generic;
using BeatSaberMarkupLanguage.Components;
using UnityEngine;

namespace AutoChart.Menu;

// Fills the list and the card beside it. The menu shows one page at a time.
internal abstract class MenuPage
{
    // The rows or the card are out of date.
    public event Action? Changed;

    public abstract int RowCount { get; }

    // -1 if the selected one is not in the list.
    public abstract int SelectedRow { get; }

    // The menu shows it.
    protected bool IsOpen { get; private set; }

    protected GameObject? Card { get; private set; }

    public abstract CustomListTableData.CustomCellInfo RowAt(int row);

    public abstract void SelectRow(int row);

    public abstract void Search(string text);

    // Brings the card up to date with the selected row.
    public abstract void ShowCard();

    // Runs every frame while the page is shown.
    public virtual void Animate()
    {
    }

    public virtual void Open()
    {
        IsOpen = true;
        Card!.SetActive(true);
    }

    public virtual void Close()
    {
        IsOpen = false;
        Card!.SetActive(false);
    }

    public void Build(Transform root)
    {
        Card = Widgets.AddPart(root, GetType().Name);
        BuildCard(Card.transform);
        Card.SetActive(false);
    }

    protected abstract void BuildCard(Transform root);

    protected void Notify()
    {
        Changed?.Invoke();
    }

    protected void NotifyIfOpen()
    {
        if (IsOpen)
        {
            Notify();
        }
    }
}

// Makes the rows only when they come into view, since a music folder can hold thousands of songs.
internal sealed class LazyRows : IList<CustomListTableData.CustomCellInfo>
{
    private readonly Func<int> count;
    private readonly Func<int, CustomListTableData.CustomCellInfo> rowAt;

    public LazyRows(Func<int> count, Func<int, CustomListTableData.CustomCellInfo> rowAt)
    {
        this.count = count;
        this.rowAt = rowAt;
    }

    public int Count => count();

    public bool IsReadOnly => true;

    public CustomListTableData.CustomCellInfo this[int index]
    {
        get => rowAt(index);
        set => throw new NotSupportedException();
    }

    public IEnumerator<CustomListTableData.CustomCellInfo> GetEnumerator()
    {
        for (int row = 0; row < Count; row++)
        {
            yield return rowAt(row);
        }
    }

    IEnumerator IEnumerable.GetEnumerator()
    {
        return GetEnumerator();
    }

    public void Add(CustomListTableData.CustomCellInfo item)
    {
        throw new NotSupportedException();
    }

    public void Clear()
    {
        throw new NotSupportedException();
    }

    public bool Contains(CustomListTableData.CustomCellInfo item)
    {
        return false;
    }

    public void CopyTo(CustomListTableData.CustomCellInfo[] array, int arrayIndex)
    {
        throw new NotSupportedException();
    }

    public int IndexOf(CustomListTableData.CustomCellInfo item)
    {
        return -1;
    }

    public void Insert(int index, CustomListTableData.CustomCellInfo item)
    {
        throw new NotSupportedException();
    }

    public bool Remove(CustomListTableData.CustomCellInfo item)
    {
        throw new NotSupportedException();
    }

    public void RemoveAt(int index)
    {
        throw new NotSupportedException();
    }
}
