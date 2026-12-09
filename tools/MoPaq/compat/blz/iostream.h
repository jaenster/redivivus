// Ours, not original: the 2024 Storm/OsClient/bc API the MoPaq tools were written against, mapped
// onto Redivivus's 1.14d Storm.
//
// blz, Blizzard's own C++ library (blz.dir), as far as the tools use it: the standard streams and
// endl, and make_unique for arrays. The standard library's are the same thing for these uses; cout
// and cerr stay synchronised with stdio, so output mixed with printf keeps its order.
#pragma once
#include <iostream>
#include <memory>

namespace blz {
using std::cerr;
using std::cout;
using std::endl;
using std::make_unique;
using std::unique_ptr;
} // namespace blz
