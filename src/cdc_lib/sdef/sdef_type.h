#ifndef CDC_LIB_SDEF_SDEF_TYPE_H
#define CDC_LIB_SDEF_SDEF_TYPE_H
#include <cstdint>
#include <string>

namespace cdc_lib::sdef
{
    struct sdef_node;

    enum class sdef_primitive_type
    {
        none,
        bool8,
        int8,
        uint8,
        int16,
        uint16,
        int32,
        uint32,
        int64,
        uint64,
        float32,
        float64,
        string
    };

    struct sdef_type_ref
    {
        std::string type_name{};
        sdef_primitive_type primitive_type{sdef_primitive_type::none};
        std::uint8_t pointer_levels{};

        sdef_node* type{nullptr}; //< For enums, structs, variants
    };
}

#endif
