# Wordle on the reader

    python3 words.py ../../build/dictionary/English ../../firmware/src/wordle/WordList.h
    swift letters.swift ../../firmware/lib/EpdFont/builtinFonts/source/NotoSans/NotoSans-Bold.ttf \
        ../../firmware/src/wordle/Letters.h ../../firmware/src/components/icons/wordle.h

- `words.py`: the guesses that count, from WordNet 3.0 (the reader's dictionary) and macOS's `/usr/share/dict/web2`.
- `letters.swift`: the big letters on the tiles and the icon on the home page.
