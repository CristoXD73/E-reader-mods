# The reader's English dictionary

`build.py` turns Princeton's WordNet 3.0 into the StarDict files the reader looks words up in (147,513 words and
17,779 other forms, 24 MB), with the small index files it would otherwise make itself.

    python3 build.py FOLDER_WITH_WORDNET/dict ../../build/dictionary/English

- Source: https://wordnetcode.princeton.edu/3.0/WNdb-3.0.tar.gz (free to use and pass on; its copyright line is in `english.ifo`).
- `irregular.txt`: went=go and the like. `extra.txt`: little words, old words and contractions WordNet leaves out.
- On the reader: `/.dictionaries/English/`, settings `dictionaryName="English"` and `vocabularyHistoryEnabled=1`.
- Checked against five books (469,000 words): 99 % of the running text is found; the rest are names and invented words.
- Looked-up words are kept in `/vocabulary.jsonl` on the card; "My Words" shows them.
