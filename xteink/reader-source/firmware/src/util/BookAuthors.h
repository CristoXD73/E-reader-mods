#pragma once

#include <string>

// Authors that were wrong in the book's file and were put right with the Open Library ("Stephen Jay Gould" for Steven
// Gould's Jumper). The books themselves are not changed; what was found is kept in /.crosspoint/authors.json.
namespace bookauthors {

// Whether this book was looked up already with this author in its file.
bool checked(const std::string& path, const std::string& author);
// Remembers the answer; right is empty when the author was fine or nothing sure was found.
void remember(const std::string& path, const std::string& author, const std::string& right);
// Puts the right name in, if there is one for exactly this name.
void fix(const std::string& path, std::string& author);

}  // namespace bookauthors
