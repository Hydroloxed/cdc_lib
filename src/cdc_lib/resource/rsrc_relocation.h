#ifndef CDC_LIB_RESOURCE_RSRC_RELOCATION_H
#define CDC_LIB_RESOURCE_RSRC_RELOCATION_H
#include "rsrc_resolve_object.h"
#include <optional>
#include <score/binary_io/binary_io.h>
#include <stdexcept>
#include <vector>

namespace cdc_lib::resource
{
enum class cooked_relocation_type
{
    internal,
    external,
    resource_id,
    resource_id16,
    resource_pointer
};

struct cooked_relocation
{
    unsigned src_ptr_offset{0};
    unsigned dest_ptr_offset{0};
    std::optional<cooked_resource_guid> resource{};
    cooked_relocation_type type{};

    [[nodiscard]] bool is_internal() const noexcept
    {
        return !resource.has_value();
    }
    [[nodiscard]] bool is_external() const noexcept
    {
        return resource.has_value();
    }
};

class relocation_table_invalid : public std::runtime_error
{
public:
    explicit relocation_table_invalid(const std::string& a_message)
        : std::runtime_error{a_message}
    {
    }
};
[[nodiscard]] std::vector<cooked_relocation>
load_relocation_table(score::binary_io::input_interface& input_interface);

void
write_relocation_table(score::binary_io::output_interface& a_output_interface,
                       std::vector<cooked_relocation> a_relocations,
                       std::string& a_resource_data);
} // namespace cdc_lib::resource

#endif
