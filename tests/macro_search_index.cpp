#include "../src/ui/macro_search_index.hpp"
#include <cassert>
#include <string>
#include <vector>
int main() {
    std::vector<std::string> names{"alpha", "alphabet", "banana", "aaaaa", "alp-ha", "xalpha"};
    geobot::MacroSearchIndex index;
    for (auto const& name : names) index.add(name);
    for (std::string q : {"", "a", "al", "alpha", "aaaa", "alp-ha", "missing", "banana", "alphax"}) {
        std::vector<size_t> expected;
        for (size_t i=0;i<names.size();++i) if(names[i].find(q)!=std::string::npos) expected.push_back(i);
        assert(index.find(q,[&](size_t i){return names[i].find(q)!=std::string::npos;})==expected);
    }
}
