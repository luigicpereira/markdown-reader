# Markdown Example

This file shows **every formatting option** supported by *Markdown Reader*.
Click the green **View** button to switch to edit mode and see the original text.

[Go to Tables](#tables) · [Go to Footnotes](#footnotes)

## Headings

# Heading 1
## Heading 2
### Heading 3
#### Heading 4
##### Heading 5
###### Heading 6

Setext heading level 1
======================

Setext heading level 2
----------------------

## Emphasis

Text in **bold**, in __bold__, in *italic*, in _italic_, in ***bold and italic***,
~~strikethrough~~, ==highlight==, H~2~O (subscript), x^2^ (superscript) and `inline code`.
Also <u>underline</u>, <kbd>Ctrl</kbd>+<kbd>C</kbd>, <sub>sub</sub> and <sup>sup</sup> in HTML.

Escapes: \*not italic\*, \# not a heading, \`not code\`.
Entities: &copy; &reg; &trade; &mdash; &rarr; &hearts; &#9731; &#x1F600;

Forced line break with two spaces at the end  
of this line, or with a backslash\
on this one.

## Lists

- List item
- Another item with **bold**
  - Subitem
  - Another subitem
    - Third level
- Last item

1. First
2. Second
   1. Numbered subitem
   2. Another subitem
3. Third

5) List starting at 5
6) Six

- [x] Completed task
- [ ] Pending task
- [ ] Another task

* "Loose" list with paragraphs

  Second paragraph of the same item.

* Next item

## Quotes

> This is a quote.
> It continues in the same quote, with *emphasis* and `code`.
>
> > Nested quote.

> [!NOTE]
> GitHub-style alert (note).

> [!WARNING]
> Be careful with this.

## Code

```c
#include <stdio.h>

int main(void) {
    printf("Hello, world!\n");   /* comment */
    return 0;
}
```

    Indented code block
    with four spaces.

~~~sql
SELECT ITEM.ITEM_CD
  FROM ORD_ITEM  ITEM
 WHERE ITEM.ITEM_ST = 'A'
~~~

## Tables

| Left aligned | Centered | Right aligned |
|:-------------|:--------:|--------------:|
| apple        | **10**   | $1.50         |
| banana       | *20*     | $0.99         |
| `code`       | ~~30~~   | $12.00        |

## Links and images

- Inline link: [Wikipedia](https://en.wikipedia.org/wiki/Markdown "Markdown on Wikipedia")
- Reference link: [CommonMark][cm] and [GitHub][]
- Autolink: <https://commonmark.org> and email <someone@example.com>
- Bare URL: https://www.markdownguide.org
- Link to another file: [Read Me](readme.md)

Local image:

![Example image](image.png)

Remote image (becomes a link): ![Remote logo](https://example.com/logo.svg)

[cm]: https://commonmark.org
[GitHub]: https://github.com

## Horizontal rule

Above the rule.

---

Below the rule.

## Definition list

Markdown
: Lightweight markup language created by John Gruber.

RTF
: Format used internally to display the formatted text.

## Footnotes

Here is a footnote[^1] and another footnote[^note].

[^1]: First footnote.
[^note]: Second footnote, with **formatting**.

<!-- This HTML comment does not appear in the view -->

End of the example. 🎉
