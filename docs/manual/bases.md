# Number bases and bit operations

[← Fractions, units and precision](numbers.md) · [Manual](README.md) · [Complex numbers →](complex.md)

[Number bases](#number-bases) · [Programmer keys](#programmer-keys) · [Word size](#word-size)

## Number bases

Press **BASE** directly below A or tap the base indicator at the top. The A–D keys become **BIN**, **OCT**, **DEC**, and **HEX**. The current base is highlighted. E and F become **STWS** and **RCWS**. Choose a base to restore the memory keys, or tap the indicator again or press Escape to cancel. On a keyboard, press **F3** followed by **B**, **O**, **D**, or **H**. New sessions start in decimal. The saved session remembers your choice.

Ordinary numbers use decimal digits. Calculations between two ordinary numbers retain signed arithmetic and full precision. Press **#** before each unsigned word to use the selected base. For example, in HEX, **10 SPC #10 ENTER** puts decimal 10 and hexadecimal #10h (16) on the stack. Switch to BIN and only the word changes appearance, to **#10000b**.

To convert an existing value, press **← #** (R→B). With HEX selected and a 64-bit word, **← 0 ← #** displays the current Unix time in hexadecimal. Press **→ #** (B→R) to return to decimal. R→B rounds to the nearest integer (halves up), maps negatives to zero and keeps only the current word width. B→R uses the visible bits. Converting a value already in the requested form leaves it unchanged.

<p align="center">
  <img src="../screenshots/preview-dark-hex.png" width="320" alt="OmaRPN in HEX showing decimal 16 and 255 alongside their hexadecimal equivalents #10h and #FFh">
</p>

To enter one word in a different base, type a lowercase suffix on the keyboard. In HEX, `#1010b` gives `#Ah`, `#377o` gives `#FFh`, and `#255d` also gives `#FFh`. In DEC, `#FFh` gives `#255d`. Use uppercase **B** and **D** for hexadecimal digits to distinguish them from **b** and **d**. The calculator checks typed digits against the suffix or, if omitted, the selected base when you finish the number.

On the keypad, press **#** then **BASE** and choose the input base before entering digits. For example, with DEC selected, **# BASE HEX ← 6 ← 6 ENTER** gives **#255d**. The suffix stays at the end of the entry, and the stack display base stays DEC. Backspace removes the suffix first.

After **#**, the keypad dims unavailable digits and disables the decimal point and EEX. SPC starts a fresh decimal entry. Backspace over **#** to return to decimal input.

- **BIN** accepts 0 and 1.
- **OCT** accepts 0–7.
- **DEC** accepts 0–9.
- **HEX** accepts 0–9 and A–F. Tap the lavender **←** before each digit from **1** through **6** to enter A through F, or type the letters directly. During hexadecimal entry, C and E enter digits. The A–F toolbar still controls memory.

Switching bases commits a complete entry in its original base. An incomplete exponent or an invalid word keeps the entry and display base unchanged. Undo restores the previous base and entry.

Copying a stacked word includes its base suffix. Paste accepts **#101b**, **#377o**, **#255d** and **#FFh** in any base. A word without a suffix uses the selected base. Unprefixed numbers paste as decimals. Word entry and paste keep the low 64 bits.

## Programmer keys

Use the row below A–F in any base, including DEC. On the keyboard, **Ctrl+1** through **Ctrl+6** select these keys from left to right. Press the left or right arrow first for a shifted operation.

| Key | ← Lavender | → Cyan |
| --- | --- | --- |
| BASE | MASKL | MASKR |
| AND | NAND | BSET |
| OR | NOR | BCLR |
| XOR | NOT | BTST |
| SHL | ROL | #B |
| SHR | ROR | ASR |

- With ordinary numbers, **AND**, **OR**, **XOR**, **NOT**, **NAND**, and **NOR** use Boolean logic. Zero is false. Every other value, including a negative number or fraction, is true. The result is an ordinary 0 or 1.
- With a word operand, these keys operate bit by bit and return a word. For example, in DEC, **2 ENTER 4 AND** gives **1**, while **#2 ENTER #4 AND** gives **#0d**. **#B** counts set bits.
- **SHL** and **SHR** shift Y left or right by X positions, filling with zeros. **ASR** copies the high bit into the vacated positions. **ROL** and **ROR** rotate left and right, wrapping around at the word size.
- **BSET**, **BCLR**, and **BTST** set, clear, or test bit X of Y. The low bit is position 0. BTST returns 1 or 0.
- **MASKL** and **MASKR** set the leftmost or rightmost X bits of an otherwise empty word. X can range from zero through the word size.

Bitwise operations require integers. Data uses the low bits of the configured word and results are unsigned. Counts and positions use the full nonnegative input. For example, with 8-bit words in HEX, **#81 ENTER 1 ← SHL** rotates left to give **#3h**, and **4 ← BASE** produces **#F0h**.

## Word size

Words in all four bases share an unsigned word size that defaults to **64 bits**. To set it, enter a bit count in DEC, open BASE, and tap **STWS** (Store Wordsize). This consumes X and rounds it to the nearest integer, which must be 1–64. **RCWS** (Recall Wordsize) pushes the current count as a decimal value. Undo and saved sessions include the word size.

Narrowing the width hides high bits on the stack and in memory. Widening it reveals those bits again. Arithmetic between words uses the visible bits and wraps results to the selected width. Division drops the remainder. For example, set **8 STWS** in DEC and switch to HEX. **#FF ENTER #1 +** gives **#0h**, and **#7 ENTER #2 ÷** gives **#3h**.

For **+**, **−**, **×** and **÷**, mixing a word and an ordinary number converts the ordinary number with **R→B** first. The result is a word. In DEC with 8-bit words, **#7 ENTER 2 ÷** gives **#3d**. For a decimal result, use **B→R** first. **#7 ENTER → # 2 ÷** gives **3.5**. If the divisor rounds or wraps to zero, the calculation stops and leaves the entry intact.

---

[← Fractions, units and precision](numbers.md) · [Manual](README.md) · [Complex numbers →](complex.md)
