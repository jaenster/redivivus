// Compile the original unqualified module namespace for the x86 type descriptor.
#include <typeinfo>

namespace crashy {
class Report {};
}

const type_info & typeReport = typeid(crashy::Report);
