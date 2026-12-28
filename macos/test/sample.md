# ReadMD on the Mac

A paragraph with **bold**, *italic*, ~~struck~~, `inline code` and a [link](https://readmd.org).
Jump to [the table](#a-table) or open [the second page](second.md). Unicode: café, Ελληνικά, বাংলা, 漢字, 🙂.

## Lists

- First bullet
  - Nested bullet with a long line that has to wrap onto a second line so the hanging indent can be seen clearly
- Second bullet

1. One
2. Two

- [x] Done task
- [ ] Open task

## Quotes and code

> A quote over one paragraph.
>
> And a second one, with a nested quote:
>
> > Inside.

> [!NOTE]
> A note box.

```c
int main(void) {
    return 0;
}
```

---

==Marked==, H~2~O, x^2^, <u>underlined</u> :rocket:

<details>
<summary>A folded section</summary>

Hidden until opened.

</details>

## A table

| Left | Centre | Right |
|:-----|:------:|------:|
| a    |   b    |     1 |
| a longer cell with several words in it | b | 1000 |

A footnote.[^1]

![A missing picture](missing.png) and a remote one: ![remote](https://example.com/x.png)

![The ReadMD icon](../../branding/store/1-reading.png)

A picture inside the file (green), and one beside it (blue):

![embedded](data:image/png;base64,iVBORw0KGgoAAAANSUhEUgAAAHgAAAAoCAIAAAC6iKlyAAAAZUlEQVR4nO3QAQkAIADAMHNYxHhWt4XCHTzA2Zh76ULj+cEngQbdCjToVqBBtwINuhVo0K1Ag24FGnQr0KBbgQbdCjToVqBBtwINuhVo0K1Ag24FGnQr0KBbgQbdCjToVqBB71QHdtk84tNi/TgAAAAASUVORK5CYII=)

![beside](beside.png)

[^1]: The footnote text.
