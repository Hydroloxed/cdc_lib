#include "sdef_type.h"

namespace cdc_lib::sdef
{
[[nodiscard]] bool
primitive_is_int(sdef_primitive_type a_type)
{
    using enum sdef_primitive_type;
    switch(a_type)
    {
    case int8:   return true;
    case int16:  return true;
    case int32:  return true;
    case int64:  return true;
    case uint8:  return true;
    case uint16: return true;
    case uint32: return true;
    case uint64: return true;
    default:     return false;
    }
}
} // namespace cdc_lib::sdef