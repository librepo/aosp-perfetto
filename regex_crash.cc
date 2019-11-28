#include <string>
#include <regex>

int main() {
  std::string s(389, ' ');
  std::regex r(R"(\s+\s*(\d+|-+)?\)?\s?\[)");
  std::smatch matches;
  bool result = std::regex_search(s, matches, r);
  printf("Result %d", result);
}
 
