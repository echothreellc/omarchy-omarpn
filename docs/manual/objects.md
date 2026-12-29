# Variables, lists and strings

[← Statistics](statistics.md) · [Manual](README.md) · [Script files →](scripts.md)

[Named variables](#named-variables) · [Lists](#lists) · [Strings](#strings)

## Named variables

For the desktop, see [Variables](desktop.md#variables).

Use `sto` to move the top value into a named variable, `rcl` to push a copy,
and `purg` to delete the variable. Type `vars` to list names and values in
alphabetical order. Try these lines at the interactive prompt.

```text
5 'radius' sto
vars
radius sq pi *
'radius' purg
```

The calculation gives `78.53981634`. To run it from a shell, use
`omarpn-cli "5 'radius' sto radius sq pi *"`. In JSON mode the
`variables` field lists the formatted values.

Names are case-sensitive. Start with an ASCII letter and use letters,
digits or underscores after it. For `sto`, `rcl` and `purg`,
OmaRPN also accepts an unquoted target name.
With or without quotes, names cannot be CLI commands, constants, `e`, or
registers `A` through `F`. Put the target immediately before `sto`, `rcl` or
`purg` in the same submission.

Storing again replaces the previous value. Named `sto` and `stoA` through `stoF` all consume x.
Use `dup` first to keep a copy on the stack. Variables retain
full precision and word type. Use `undo` to reverse a store or deletion.

## Lists

Braces group values into one stack object. Lists can span lines and contain
numbers, fractions, units, words, strings, quoted expressions, programs and
other lists. For example, `{ 1 "red" { 2 3 } << 1 + >> }` has four items.
The program stays unevaluated. Items retain their full precision and type.
Lists can nest 16 levels deep and contain up to 10,000 items across all levels.

| Operation | Example | Result |
| --- | --- | --- |
| Pack the preceding n objects in stack order | `7 4 9 3 ->list` | `{ 7 4 9 }` |
| Unpack and leave the count on top | `{ 7 4 9 } list->` | `7 4 9 3` |
| Count top-level items | `{ 1 { 2 3 } } size` | `2` |
| Read a one-based position | `{ 7 4 9 } 2 get` | `4` |
| Replace an item | `{ 7 4 9 } { 2 } 8 put` | `{ 7 8 9 }` |
| Find the first exact match, or zero if absent | `{ 7 4 7 } 7 pos` | `1` |
| Join lists | `{ 1 2 } { 3 } +` | `{ 1 2 3 }` |
| Append or prepend a single object | `"a" { 2 } +` | `{ "a" 2 }` |

Both `get` and `put` accept an integer index or a single-item list.
Use a quoted global or local name to access a stored list directly.
Named `put` updates the variable and leaves no result.

```text
{ 0 0 0 } board sto
'board' 2 "X" put
'board' 2 get
```

The last line returns `"X"`. Both commands preserve LAST X.
Packing, unpacking, `size` and `pos` save the original x in LAST X.
Unpacking needs room for every item and the count on the 100-level stack.
For strings, `size` counts Unicode code points and `pos` finds a substring.

The Unicode spellings `→list` and `list→` also work.

## Strings

Double quotes put text on the stack. Single quotes still delimit algebraic
expressions and names. Spaces, `#`, and program commands inside a string
are literal. Use `""` for an empty string, `\"` for a quote and `\\` for a
backslash. OmaRPN accepts single-line strings without control characters,
up to 65,536 UTF-16 code units including quotes and escapes.

| Command | Effect | Example |
| --- | --- | --- |
| `→str` or `->str` | Convert x using the current display format. An existing string stays unchanged. | `42 →str` gives `"42"` |
| `str→` or `str->` | Consume a string and execute its contents as RPN. | `"7 3 -" str→` gives `4` |
| `+` | If either operand is a string and neither is a list, join y then x, converting the other operand as above. | `"Score: " 12 +` gives `"Score: 12"` |

The ASCII arrow spellings are OmaRPN aliases. Quote the whole expression in
a shell to protect both the double quotes and the redirection character.

```sh
omarpn-cli '<< "Player " swap + >> label sto "X" label'  # "Player X"
omarpn-cli '10 "3 -" str->'                             # 7
```

Use `str→` only with trusted text. It can change variables and calculator
modes. It shares program limits and exclusions, including the ban on
interactive commands and reports. A program literal becomes a program
object on the stack. Use `eval` to run that object. A failed conversion
restores the original string and calculator state. A successful conversion
is one undo step. Display rounding can lose digits in a string, so use
`lastx` to recover the original operand.

---

[← Statistics](statistics.md) · [Manual](README.md) · [Script files →](scripts.md)
