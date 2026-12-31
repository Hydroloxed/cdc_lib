#include "sobj_parse.h"
#include <cassert>
#include <cdc_lib/resource/rsrc_reloc_input_stream.h>
#include <cdc_lib/sdef/sdef_node.h>
#include <cdc_lib/sdef/sdef_type.h>
#include <cdc_lib/sdef/sobj_node.h>
#include <memory>
#include <score/binary_io/binio_strings.h>

namespace cdc_lib::sdef
{
namespace
{
std::string
read_string(resource::reloc_istream& a_data)
{
    const auto scope = resource::reloc_istream_scope{a_data, "sdef.string"};
    if(!scope)
        return {};
    return score::binary_io::read_c_string(a_data);
}

sobj_prim_data
read_primitive(resource::reloc_istream& a_data, sdef_primitive_type a_prim_type)
{
    using enum sdef_primitive_type;

    switch(a_prim_type)
    {
    case none:
        assert(false && "Compound types not supported by read_primitive. "
                        "Bug in whatever code called us. They need to handle "
                        "compound types.");
        break;
    // TODO: Should we check/warn if we read something other
    //       than 1 or 0? That would be a good chance to catch
    //       possible errors in SDEF definitions...
    case bool8:   return bool{read<std::uint8_t>(a_data) != 0};
    case float32: return read<float>(a_data);
    case float64: return read<double>(a_data);
    case uint8:   return std::uintmax_t{read<std::uint8_t>(a_data)};
    case uint16:  return std::uintmax_t{read<std::uint16_t>(a_data)};
    case uint32:  return std::uintmax_t{read<std::uint32_t>(a_data)};
    case uint64:  return std::uintmax_t{read<std::uint64_t>(a_data)};
    case int8:    return read<std::int8_t>(a_data);
    case int16:   return read<std::int16_t>(a_data);
    case int32:   return read<std::int32_t>(a_data);
    case int64:   return read<std::int64_t>(a_data);
    case string:  return read_string(a_data);
    default:
        assert(false &&
               "Unsupported primitive type. Bug in sobj::read_primitive");
        break;
    }
    return {};
}

std::unique_ptr<sobj_node> parse_sobj_impl(sdef_node* a_sdef,
                                           sobj_node* a_parent,
                                           resource::reloc_istream& a_data);

void
read_var(std::unique_ptr<sobj_node>& a_node, sobj_node* a_parent,
         sdef_node* a_sdef, resource::reloc_istream& a_data)
{
    const auto& var = a_sdef->as_var();
    if(var.type.primitive_type == sdef_primitive_type::none)
    {
        sdef_node* type = var.type.type;
        assert(type);
        if(type->is_enum())
        {
            a_node->var_data.data =
                read_primitive(a_data, type->as_enum().underlying_type);
        }
        else if(type->is_struct())
        {
            a_node = parse_sobj_impl(type, a_parent, a_data);
            // Set the sdef pointer to the variable instead of the struct
            a_node->sdef = a_sdef;
        }
        else
        {
            assert(false && "Only enums and structs are implemented for now");
        }
    }
    else
    {
        a_node->var_data.data = read_primitive(a_data, var.type.primitive_type);
    }
}

std::unique_ptr<sobj_node>
parse_sobj_impl(sdef_node* a_sdef, sobj_node* a_parent,
                resource::reloc_istream& a_data)
{
    auto node = std::make_unique<sobj_node>();
    node->sdef = a_sdef;
    node->parent = a_parent;
    if(a_sdef->is_struct())
    {
        const size_t k_no_list_size_var = -1;
        // TODO: Change this to a struct
        std::vector<std::tuple<sdef_node*, std::size_t, std::size_t,
                               resource::cooked_relocation*>>
            pending_pointers{};
        for(const auto& child : a_sdef->children)
        {
            if(child->is_var())
            {
                if(child->as_var().type.pointer_levels == 0)
                {
                    node->children.push_back(
                        parse_sobj_impl(child.get(), node.get(), a_data));
                }
                else
                {
                    auto var = std::make_unique<sobj_node>();
                    var->sdef = child.get();
                    var->parent = node.get();
                    node->children.push_back(std::move(var));

                    resource::cooked_relocation* reloc =
                        a_data.try_read_relocation();
                    assert(child->as_var().type.pointer_levels == 1 &&
                           "Sorry, only single-level pointers are supported");

                    if(reloc)
                    {
                        assert(reloc->is_internal() &&
                               "Only internal pointers are supported");
                        pending_pointers.emplace_back(
                            child.get(), node->children.size() - 1,
                            k_no_list_size_var, reloc);
                    }
                    else
                    {
                        // Null pointer.
                        // TODO: If the pointer is null we should probably
                        // validate that the list size == 0
                    }
                }
            }
        }
        for(auto& [sdef, var_idx, list_size_var_idx, ptr] : pending_pointers)
        {
            for(std::size_t i = 0; auto& child : node->children)
            {
                if(child->sdef == sdef->as_var().list_size_var)
                    list_size_var_idx = i;
                i++;
            }
        }
        for(const auto& [sdef, var_idx, list_size_var_idx, ptr] :
            pending_pointers)
        {
            auto& var = node->children.at(var_idx);
            const auto offset = ptr->dest_ptr_offset;
            resource::reloc_istream_scope scope{a_data, offset};
            assert((bool)scope);
            if(list_size_var_idx == k_no_list_size_var)
            {
                // Pointer to single item
                read_var(var, node.get(), var->sdef, a_data);
            }
            else
            {
                // List of n items
                const auto* list_var =
                    node->children.at(list_size_var_idx).get();
                assert((list_var->var_data.is_int() ||
                        list_var->var_data.is_uint()) &&
                       "Bug in SDEF, non-integer list size. SDEF should have "
                       "caught this.");
                std::uintmax_t list_size = 0;
                if(list_var->var_data.is_int())
                {
                    // TODO: We should do this validation for null pointers too
                    if(list_var->var_data.as_int() < 0)
                    {
                        const auto& var_name = list_var->sdef->as_var().name;
                        throw std::runtime_error{
                            var_name + " was negative, but list sizes must "
                                       "be positive (or zero)"};
                    }
                    list_size = list_var->var_data.as_int();
                }
                else
                {
                    list_size = list_var->var_data.as_uint();
                }
                for(std::uintmax_t i = 0; i < list_size; i++)
                {
                    auto list_item = std::make_unique<sobj_node>();
                    read_var(list_item, var.get(), var->sdef, a_data);

                    // type will be null for primitives
                    list_item->sdef = var->sdef->as_var().type.type;
                    list_item->parent = var.get();
                    var->children.emplace_back(std::move(list_item));
                }
            }
        }
    }
    else if(a_sdef->is_var())
    {
        read_var(node, a_parent, a_sdef, a_data);
    }
    return node;
}
} // namespace

std::unique_ptr<sobj_node>
parse_sobj(sdef_node* a_root_struct, resource::reloc_istream& a_data)
{
    return parse_sobj_impl(a_root_struct, nullptr, a_data);
}
} // namespace cdc_lib::sdef
