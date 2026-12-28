---
title: Sample
version: 1
---

# ReadMD sample

A paragraph with **bold**, *italic*, ~~struck~~, `inline code`, ==highlight==, H~2~O, x^2^, <u>underlined</u>, :rocket: and a [link](#tables). Footnote here.[^1]

> [!NOTE]
> A note box with a second line that is long enough to wrap when the window is narrow, so that the bar can be seen beside both lines.

## Lists

- first
  - nested
- [x] done task
- [ ] open task

1. one
2. two

## Code

```cpp
// Say hello.
int main() { return 42; }  /* done */
const char* s = "text";
```

```python
def f(x):  # comment
    return "y" * 3
```

## Tables

| Name | Qty | Notes |
|:-----|:---:|------:|
| Apple | 3 | A longer note that wraps when the column is narrow enough to need it |
| Banana | 12 | `code` |

<details><summary>More</summary>

Hidden until opened.

</details>

---

![A missing picture](nothing.png)

![The icon](../../branding/icon.svg)

[^1]: The footnote.
