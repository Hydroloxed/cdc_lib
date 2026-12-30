#ifndef CDC_LIB_RESOURCE_RSRC_RELOCATION_H
#define CDC_LIB_RESOURCE_RSRC_RELOCATION_H
#include "rsrc_resolve_object.h"
#include <optional>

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
} // namespace cdc_lib::resource

#endif
