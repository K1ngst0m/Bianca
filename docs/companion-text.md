# Companion translations

A text pack translates selected DS conversations for the Chinese, Arabic or Korean PS2 edition. It can replace a speaker label and a line. The cartridge still controls who speaks, when the line plays and what happens next.

## Install a pack

1. [Import your DS game](../PLAY.md#optional-ds-content) and close Bianca.
2. In your **data folder**, create `languages` beside `game` and `saves`.
3. Put the matching `.btext` file there and start the game. Select the corresponding PS2 language and play a Remaster adventure.

| PS2 edition | Using English DS text | Using Japanese DS text |
| --- | --- | --- |
| Chinese | `party-zh-en.btext` | `party-zh-ja.btext` |
| Arabic | `party-ar-en.btext` | `party-ar-ja.btext` |
| Korean | `party-ko-en.btext` | `party-ko-ja.btext` |

With a US cartridge, these editions use English as the source. A Japanese-only library uses Japanese. Remove the file to go back to cartridge text. The Korean-patched cartridge already speaks Korean and ignores packs. Partial packs are fine. Untranslated pages stay in the source language. The game log reports a rejected pack under `[party]`.

## Write your own

Only authors need Python. Run these commands from the source tree, replacing `DATA` with your data folder. Use `ja.bchat` for a Japanese source. With a development build, read from `.local/run/companions` instead.

```sh
python3 tools/companion_text.py "DATA/game/companions/en.bchat" > ids.tsv
```

The index lists page IDs and required name placeholders without exporting the dialogue. Match a page to the one you see in game. Start a new UTF-8 TSV file and include only the pages you translate. Each row has three columns separated by tabs.

| Page ID | Speaker | Dialogue |
| --- | --- | --- |
| A number from the index | A name, placeholder or empty field | One page of text |

- Keep all numbered placeholders such as `{2}` in the same column and with the same count as the index. You can move them within the column.
- Use `|` for a line break. Write Arabic in reading order. The compiler shapes and reorders each row of dialogue.
- Keep names within 16 characters and dialogue within 2,048 characters per page. Blank lines and lines starting with `#` are ignored.
- Short story messages must also fit the original window and character set. Allow three rows of 18 cells including a row for the speaker and four cells per name token. Only tokens 1 through 3 fit that message system. Longer or unsupported story pages keep their original text.
- Check the result in game. A code point missing from the bundled font or a malformed entry invalidates the pack.

```sh
python3 tools/companion_text.py "DATA/game/companions/en.bchat" --target zh --input mine.tsv --out DATA/languages
```

For Korean, use `--target ko`. For Arabic, install `arabic-reshaper` and `python-bidi` in a Python environment and use `--target ar`. The compiler replaces the matching pack in the output directory. Keep your TSV as the editable source. Share only your own translation material, never game files, cartridge data, fonts or saves.
