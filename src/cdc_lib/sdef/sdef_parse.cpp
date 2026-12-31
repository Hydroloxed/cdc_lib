#include "sdef_parse.h"
#include <algorithm>
#include <cassert>
#include <cctype>
#include <cdc_lib/sdef/sdef_node.h>
#include <cdc_lib/sdef/sdef_type.h>
#include <fmt/format.h>
#include <optional>
#include <stdexcept>
#include <string>
#include <string_view>
#include <tinyxml2.h>

namespace cdc_lib::sdef
{
namespace
{
bool
check_type(const tinyxml2::XMLElement* a_xml_node, std::string_view a_name)
{
    assert(a_xml_node);

    const auto comp_ci = [](char a_a, char a_b) -> bool
    {
        return std::tolower(static_cast<unsigned char>(a_a)) ==
               std::tolower(static_cast<unsigned char>(a_b));
    };

    const auto name = std::string{a_xml_node->Name()};
    return std::ranges::equal(name, a_name, comp_ci);
}

void
require_string_attr(const tinyxml2::XMLElement* a_node, const char* a_name)
{
    assert(a_node);
    if(a_node->FindAttribute(a_name) == nullptr)
        throw std::runtime_error{
            fmt::format("Element '{}' is missing required attribute '{}'",
                        a_node->Name(), a_name)};
}

std::optional<std::string>
get_string_attr(const tinyxml2::XMLElement* a_xml_node, const char* a_name)
{
    assert(a_xml_node);

    const char* value = nullptr;
    if(a_xml_node->QueryStringAttribute(a_name, &value) ==
       tinyxml2::XML_SUCCESS)
        return value;
    return std::nullopt;
}

sdef_primitive_type
get_primitive_type(std::string_view a_type)
{
    if(a_type == "bool8")
        return sdef_primitive_type::bool8;
    if(a_type == "int8")
        return sdef_primitive_type::int8;
    if(a_type == "uint8")
        return sdef_primitive_type::uint8;
    if(a_type == "int16")
        return sdef_primitive_type::int16;
    if(a_type == "uint16")
        return sdef_primitive_type::uint16;
    if(a_type == "int32")
        return sdef_primitive_type::int32;
    if(a_type == "uint32")
        return sdef_primitive_type::uint32;
    if(a_type == "int64")
        return sdef_primitive_type::int64;
    if(a_type == "uint64")
        return sdef_primitive_type::uint64;
    if(a_type == "float32")
        return sdef_primitive_type::float32;
    if(a_type == "float64")
        return sdef_primitive_type::float64;
    if(a_type == "string")
        return sdef_primitive_type::string;
    return sdef_primitive_type::none;
}

sdef_type_ref
get_type(std::string_view a_type_name, sdef_node* a_node)
{
    sdef_type_ref type;
    type.type_name = a_type_name;
    std::string_view type_name = a_type_name;
    for(auto it = a_type_name.rbegin(); it != a_type_name.rend() && *it == '*';
        it++)
        type.pointer_levels++;
    if(type.pointer_levels != 0)
        type_name = type_name.substr(0, type_name.size() - type.pointer_levels);
    type.primitive_type = get_primitive_type(type_name);

    if(type.primitive_type == sdef_primitive_type::none)
    {
        type.type = a_node->find_type(type_name);
        if(type.type == nullptr)
            throw std::runtime_error{"Invalid type " + std::string{type_name}};
    }
    return type;
}

void
resolve_list_size_attributes(sdef_node& a_struct_node)
{
    assert(a_struct_node.is_struct());

    // FIXME: This can probably be done in a much nicer way...
    for(auto& list_pointer : a_struct_node.children)
    {
        if(!list_pointer->is_var())
            continue;

        const auto& list_size_var_name =
            list_pointer->as_var().list_size_var_name;
        if(list_size_var_name.empty())
            continue;

        if(list_pointer->as_var().type.pointer_levels == 0)
            throw std::runtime_error{
                "Only pointers can have \"listsize\" attributes"};

        for(auto& list_size : a_struct_node.children)
        {
            if(list_size->is_var() &&
               list_size->as_var().name == list_size_var_name)
            {
                list_pointer->as_var().list_size_var = list_size.get();
                break;
            }
        }
        const auto* list_size_var = list_pointer->as_var().list_size_var;
        if(!list_size_var)
            throw std::runtime_error{list_size_var_name + " doesn't exist"};
        const auto& list_size_type = list_size_var->as_var().type;
        if(!primitive_is_int(list_size_type.primitive_type) ||
           list_size_type.pointer_levels != 0)
            throw std::runtime_error{list_size_var_name + "is not an integer"};
    }
}

void
do_subtree(tinyxml2::XMLElement* a_xml_node, sdef_node& a_node)
{
    if(check_type(a_xml_node, "module"))
    {
        if(a_node.parent)
        {
            // FIXME: Should we allow non-top-level modules? That would
            //        complicate the .h exporter...
            throw std::runtime_error{"Module definitions must be top-level"};
        }

        require_string_attr(a_xml_node, "name");
        require_string_attr(a_xml_node, "namespace");

        a_node.data = sdef_module{};
        a_node.as_module().name = get_string_attr(a_xml_node, "name").value();
        a_node.as_module().cpp_namespace =
            get_string_attr(a_xml_node, "namespace").value();
    }
    else if(check_type(a_xml_node, "struct"))
    {
        require_string_attr(a_xml_node, "name");

        a_node.data = sdef_struct{};
        a_node.as_struct().name = get_string_attr(a_xml_node, "name").value();
    }
    else if(check_type(a_xml_node, "enum"))
    {
        require_string_attr(a_xml_node, "name");
        require_string_attr(a_xml_node, "underlying");

        a_node.data = sdef_enum{};
        a_node.as_enum().name = get_string_attr(a_xml_node, "name").value();

        std::string underlying =
            get_string_attr(a_xml_node, "underlying").value();
        a_node.as_enum().underlying_type = get_primitive_type(underlying);

        if(a_node.as_enum().underlying_type == sdef_primitive_type::none)
            throw std::runtime_error{"Invalid type " + underlying};
    }
    else if(check_type(a_xml_node, "var"))
    {
        require_string_attr(a_xml_node, "name");
        require_string_attr(a_xml_node, "type");

        a_node.data = sdef_var{};
        a_node.as_var().name = get_string_attr(a_xml_node, "name").value();
        const auto type_name = get_string_attr(a_xml_node, "type").value();
        a_node.as_var().type = get_type(type_name, &a_node);
        const auto list_size_var_name = get_string_attr(a_xml_node, "listsize");
        a_node.as_var().list_size_var_name = list_size_var_name.value_or("");
    }
    else
    {
        throw std::runtime_error{
            fmt::format("Unknown element: '{}'", a_xml_node->Name())};
    }
    for(auto* child = a_xml_node->FirstChildElement(); child;
        child = child->NextSiblingElement())
    {
        a_node.children.push_back(std::make_unique<sdef_node>(&a_node));
        auto& new_node = *a_node.children.back();
        do_subtree(child, new_node);
    }
    if(a_node.is_struct())
        resolve_list_size_attributes(a_node);
}
} // namespace

sdef_node
parse_sdef(const std::string& a_sdef_file_data)
{
    tinyxml2::XMLDocument doc;
    const auto parse_error = doc.Parse(a_sdef_file_data.c_str());
    if(parse_error != tinyxml2::XML_SUCCESS)
        throw std::runtime_error{std::string{"Parsing failed: "} +
                                 doc.ErrorStr()};

    sdef_node root{nullptr};
    if(doc.FirstChildElement() == nullptr ||
       doc.FirstChildElement()->NextSiblingElement() != nullptr)
        throw std::runtime_error{"You must have exactly one root element"};
    do_subtree(doc.FirstChildElement(), root);
    return root;
}
} // namespace cdc_lib::sdef
