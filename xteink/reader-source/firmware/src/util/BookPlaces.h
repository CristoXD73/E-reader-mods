#pragma once

// Where books are kept on the card. The Library, the shelf and the list of recent books all go by this one rule, so an
// app may write any file it likes into a folder of its own: it never turns up as a book. See docs/book-places.md.
namespace bookplaces {

// Tells the Library. Called at the start and when the folder for downloads was changed; a Library that was made by
// another rule is made again the next time it is opened.
void apply();

}  // namespace bookplaces
