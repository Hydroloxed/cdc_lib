#include <cassert>
#include <cdc_lib/core/core_crc32.h>
#include <cdc_lib/file/archive_fs.h>
#include <cdc_lib/resource/rsrc_resolve_object.h>
#include <cdc_lib/resource/rsrc_resource_db.h>
#include <cdc_lib/resource/tras/pc_w/tras_pc_w_resolve_object.h>
#include <cstdlib>
#include <cxxopts.hpp>
#include <fmt/core.h>
#include <fmt/ostream.h>
#include <fstream>
#include <ranges>
#include <score/binary_io/binary_io.h>
#include <score/binary_io/binio_strings.h>
#include <score/containers/simple_lookup_table.h>

namespace
{
    [[nodiscard]] std::string to_string( cdc_lib::resource::cooked_resolve_section_type a_section_type )
    {
        switch( a_section_type )
        {
            case cdc_lib::resource::cooked_resolve_section_type::unknown: return "unknown";
            case cdc_lib::resource::cooked_resolve_section_type::general: return "general";
            case cdc_lib::resource::cooked_resolve_section_type::animation: return "animation";
            case cdc_lib::resource::cooked_resolve_section_type::texture: return "texture";
            case cdc_lib::resource::cooked_resolve_section_type::wave: return "wave";
            case cdc_lib::resource::cooked_resolve_section_type::dtp: return "dtp";
            case cdc_lib::resource::cooked_resolve_section_type::script: return "script";
            case cdc_lib::resource::cooked_resolve_section_type::shader: return "shader";
            case cdc_lib::resource::cooked_resolve_section_type::material: return "material";
            case cdc_lib::resource::cooked_resolve_section_type::object: return "object";
            case cdc_lib::resource::cooked_resolve_section_type::render_resource: return "render_resource";
            case cdc_lib::resource::cooked_resolve_section_type::collision_mesh: return "collision_mesh";
        }
        assert( false );
        return "";
    }
    [[nodiscard]] cdc_lib::resource::cooked_resolve_section_type
        string_to_section_type( const std::string& a_string )
    {
        if( a_string == "general" || a_string == "gnrl" )
            return cdc_lib::resource::cooked_resolve_section_type::general;
        if( a_string == "animation" || a_string == "anim" )
            return cdc_lib::resource::cooked_resolve_section_type::animation;
        if( a_string == "texture" || a_string == "tex" )
            return cdc_lib::resource::cooked_resolve_section_type::texture;
        if( a_string == "wave" || a_string == "wav" || a_string == "sound" || a_string == "snd" )
            return cdc_lib::resource::cooked_resolve_section_type::wave;
        if( a_string == "dtp" )
            return cdc_lib::resource::cooked_resolve_section_type::dtp;
        if( a_string == "script" || a_string == "scrt" )
            return cdc_lib::resource::cooked_resolve_section_type::script;
        if( a_string == "shader" || a_string == "shad" || a_string == "shdr" )
            return cdc_lib::resource::cooked_resolve_section_type::shader;
        if( a_string == "material" || a_string == "mat" || a_string == "matd" )
            return cdc_lib::resource::cooked_resolve_section_type::material;
        if( a_string == "object" || a_string == "obj" || a_string == "objt" )
            return cdc_lib::resource::cooked_resolve_section_type::object;
        if( a_string == "render_resource" || a_string == "mesh" || a_string == "terrain" || a_string == "rndr" )
            return cdc_lib::resource::cooked_resolve_section_type::render_resource;
        if( a_string == "collision_mesh" || a_string == "collide" || a_string == "cmsh" )
            return cdc_lib::resource::cooked_resolve_section_type::collision_mesh;
        fmt::print( "unknown section type {}\n", a_string );
        fmt::print( "valid section types (case-sensitive, with shorthands):\n" );
        fmt::print( "general, gnrl\n" );
        fmt::print( "animation, anim\n" );
        fmt::print( "texture, tex\n" );
        fmt::print( "wave, wav, sound, snd\n" );
        fmt::print( "dtp\n" );
        fmt::print( "script, scrt\n" );
        fmt::print( "shader, shad, shdr\n" );
        fmt::print( "material, mat, matd\n" );
        fmt::print( "object, obj, objt\n" );
        fmt::print( "render_resource, mesh, terrain, rndr\n" );
        fmt::print( "collision_mesh, collide, cmsh\n" );
        std::exit( EXIT_FAILURE ); // NOLINT(concurrency-mt-unsafe)
        return cdc_lib::resource::cooked_resolve_section_type::unknown;
    }

    cdc_lib::resource::resource_db load_db( std::string a_filename )
    {
        auto interface = score::binary_io::open_file( a_filename );
        return cdc_lib::resource::load_db( *interface );
    }
}

namespace operation_create
{
    void    add_object_references( cdc_lib::resource::resource_db& a_db,
                                   cdc_lib::resource::db_object& a_object,
                                   const cdc_lib::resource::cooked_resolve_object& a_resolve_object,
                                   bool a_dx11_only )
    {
        for( const auto& section : a_resolve_object.sections )
        {
            constexpr std::uint32_t k_spec_mask_dx11 = 0x80000000u;
            if( a_dx11_only && (section.spec_mask & k_spec_mask_dx11) == 0u )
                continue;

            if( !a_db.contains( section.guid() ) )
                a_db.insert( section.guid(), cdc_lib::resource::resource{section} );
            a_object.add_resource_ref( section.guid() );
        }
    }

    cdc_lib::resource::resource_db create_references( const cdc_lib::file::archive& a_archive,
                                                      const std::map< std::uint32_t, std::string >& a_hash_to_path,
                                                      bool a_dx11_only )
    {
        cdc_lib::resource::resource_db db{};
        auto is_resolve_object = []( std::string_view a_data )
        {
            constexpr std::size_t k_resolve_object_min_size = 0x20;
            return a_data.size() >= k_resolve_object_min_size &&
                   a_data[0] == '\x16' && a_data[1] == '\x00' && a_data[2] == '\x00' && a_data[3] == '\x00';
        };
        for( const auto& record : a_archive.records )
        {
            auto data = cdc_lib::file::read_record( a_archive, record );
            if( !is_resolve_object( data ) )
                continue;

            try
            {
                auto input_interface = score::binary_io::create_input_interface( data, std::endian::little );
                auto resolve_object = cdc_lib::resource::tras::pc_w::load_object( *input_interface );
                std::string path = a_hash_to_path.contains( record.name_hash ) ?
                                        a_hash_to_path.at( record.name_hash ) : 
                                        fmt::format( "{:08x}", record.name_hash );
                cdc_lib::resource::db_object object{path};
                add_object_references( db, object, *resolve_object, a_dx11_only );
                if( resolve_object->primary_section )
                    object.set_primary_resource_ref( resolve_object->primary_section->guid() );
                else
                    object.set_primary_resource_ref( cdc_lib::resource::cooked_resource_guid{} );
                // TODO: migrate these to new resource_db system
                // object_ref_data.includes = resolve_object->includes;
                // object_ref_data.objects_that_depend_on = resolve_object->objects_that_depend_on;
                db.insert( std::move( object ) );
            }
            catch( std::exception& )
            {
                fmt::print( "Error reading object {:16x}\n", record.name_hash );
            }
        }
        return db;
    }

    std::map< std::uint32_t, std::string > make_hash_list( std::ifstream&& a_stream )
    {
        if( !a_stream.good() )
            return {};
        // a_stream.exceptions( std::ios::badbit | std::ios::eofbit | std::ios::failbit );
        std::map< std::uint32_t, std::string > result;
        std::string path{};
        while( std::getline( a_stream, path ) )
        {
            const auto hash = cdc_lib::core::crc32( path );
            result[hash] = path;
        }
        return result;
    }

    int run( int a_argc, char** a_argv )
    {
        cxxopts::Options options( "resource_db", "Create a resource database" );
        options.add_options()
            ( "operation", "The operation to perform", cxxopts::value< std::string >() )
            ( "l,filelist", "The file containing list of files in the archive", cxxopts::value< std::string >() )
            ( "t,tiger", "The tiger files to read data from", cxxopts::value< std::string >() )
            ( "o,output", "The output file", cxxopts::value< std::string >()->default_value( "res.db" ) )
            ( "dx11", "Skip DX9 resources", cxxopts::value< bool >() )
            ( "h,help", "Print help" );
        options.parse_positional( {"operation", "tiger"} );
        options.positional_help( "<tiger files>" );
        auto result = options.parse( a_argc, a_argv );
        if( result.contains( "help") )
        {
            fmt::print( "{}\n", options.help() );
            return EXIT_FAILURE;
        }
        const auto& filename = result["tiger"].as< std::string >();
        std::ifstream stream{filename, std::ios::in | std::ios::binary};
        if( !stream.good() )
        {
            fmt::print( stderr, "Could not open file '{}'\n", filename.c_str() );
            return EXIT_FAILURE;
        }
        stream.exceptions( std::ios::badbit | std::ios::eofbit | std::ios::failbit );
        const bool dx11_only = result.contains( "dx11");
        std::map< std::uint32_t, std::string > hash_to_path{};
        if( result.contains( "filelist") )
            hash_to_path = make_hash_list( std::ifstream{result["filelist"].as< std::string >()} );
        auto input_interface = score::binary_io::create_input_interface( stream, std::endian::little );
        auto archive = cdc_lib::file::load_tiger_archive( *input_interface, filename );
        auto db = create_references( archive, hash_to_path, dx11_only );
        fmt::print( "Created resource_db for archive \"{}\"\n", filename );
        std::ofstream output{result["output"].as< std::string >(), std::ios::out | std::ios::binary};
        output.exceptions( std::ios::badbit | std::ios::eofbit | std::ios::failbit );
        auto output_interface = score::binary_io::create_output_interface( output, std::endian::little );
        cdc_lib::resource::save_db( *output_interface, db );
        return EXIT_SUCCESS;
    }
}

namespace operation_find
{
    enum class comparison
    {
        equal,
        not_equal,
        less_than,
        greater_than,
    };

    enum class filter_by
    {
        none,
        id,
        resource_type,
        section_type,
        refs,
        size,
        reloc_table_size
    };

    struct filter
    {
        filter_by by{};
        comparison compare{};
        std::uint32_t value{};
    };

    template< std::three_way_comparable value_type >
    bool perform_op( value_type a_lhs, value_type a_rhs, comparison a_comparison )
    {
        switch( a_comparison )
        {
            case comparison::equal:
                return a_lhs == a_rhs;
            case comparison::not_equal:
                return a_lhs != a_rhs;
            case comparison::less_than:
                return a_lhs < a_rhs;
            case comparison::greater_than:
                return a_lhs > a_rhs;
        }
        throw std::runtime_error{"Unknown comparison"};
    }

    constexpr score::simple_lookup_table< std::string_view, filter_by, 6 > k_filter_by_lookup =
    {
        std::pair{ "id", filter_by::id },
        std::pair{ "rt", filter_by::resource_type },
        std::pair{ "st", filter_by::section_type },
        std::pair{ "refs", filter_by::refs },
        std::pair{ "s", filter_by::size },
        std::pair{ "rs", filter_by::reloc_table_size }
    };

    /// parse filters of the form "rt=5, id=0x12345678"
    std::vector< filter > parse_filter( std::string_view a_filter )
    {
        std::vector< filter > filters;
        for( auto part : a_filter | std::views::split( ',' ) )
        {
            std::string filter_by_str{};
            std::string comparison_str{};
            std::string value_str{};
            for( auto c : part )
            {
                const std::string comparison_chars{ "=!<>" };
                // read filter_by
                if( comparison_str.empty() && comparison_chars.find( c ) == std::string::npos )
                    filter_by_str += c;
                // read comparison
                else if( comparison_chars.find( c ) != std::string::npos )
                    comparison_str += c;
                // read value
                else
                    value_str += c;
            }
            filter_by filter_by = k_filter_by_lookup.lookup_or( filter_by_str, filter_by::none );
            score::simple_lookup_table< std::string, comparison, 4 > k_comparison_lookup =
            {
                std::pair{ "=", comparison::equal },
                std::pair{ "!=", comparison::not_equal },
                std::pair{ "<", comparison::less_than },
                std::pair{ ">", comparison::greater_than }
            };
            comparison comparison = k_comparison_lookup.lookup_or( comparison_str, comparison::equal );

            std::uint32_t value = [value_str, filter_by]()
            {
                if( value_str.starts_with( "0x" ) )
                    return std::stoul( value_str.substr( 2 ), nullptr, 16 ); // NOLINT(readability-magic-numbers)
                if( filter_by == filter_by::id || filter_by == filter_by::refs )
                    return std::stoul( value_str );
                return std::stoul( value_str, nullptr, 16 ); // NOLINT(readability-magic-numbers)
            }();
            filters.emplace_back( filter{ filter_by, comparison, value } );
        }
        return filters;
    }
    bool passes_filter( const cdc_lib::resource::resource& a_resource, filter a_filter )
    {
        const auto& section_data = a_resource.get_section_metadata();
        switch( a_filter.by )
        {
            case filter_by::id:
                return perform_op( section_data.id, a_filter.value, a_filter.compare );
            case filter_by::resource_type:
                return perform_op( section_data.resource_type, static_cast< std::uint8_t >( a_filter.value ), a_filter.compare );
            case filter_by::section_type:
                return perform_op( section_data.type,
                                   static_cast< cdc_lib::resource::cooked_resolve_section_type >( a_filter.value ),
                                   a_filter.compare );
            case filter_by::refs:
                return perform_op( a_resource.get_referenced_by_objects().size(),
                                   static_cast< std::size_t >( a_filter.value ),
                                   a_filter.compare );
            case filter_by::size:
                return perform_op( section_data.size, static_cast< std::size_t >( a_filter.value ), a_filter.compare );
            case filter_by::reloc_table_size:
                return perform_op( section_data.relocation_table_size, static_cast< std::size_t >( a_filter.value ), a_filter.compare );
            case filter_by::none:
                throw std::runtime_error{"Invalid filter."};
        }
        throw std::runtime_error{"Invalid filter."};
    }

    void sort( std::vector< const cdc_lib::resource::resource* >& a_sections, filter_by a_sort_by )
    {
        if( a_sort_by == filter_by::none )
            return;
        std::sort( a_sections.begin(), a_sections.end(), [a_sort_by]( const auto& a_lhs, const auto& a_rhs )
        {
            const auto& lhs = a_lhs->get_section_metadata();
            const auto& rhs = a_rhs->get_section_metadata();
            switch( a_sort_by )
            {
                case filter_by::id:
                    return lhs.id < rhs.id;
                case filter_by::resource_type:
                    return lhs.resource_type < rhs.resource_type;
                case filter_by::section_type:
                    return lhs.type < rhs.type;
                case filter_by::refs:
                    return a_lhs->get_referenced_by_objects().size() < a_rhs->get_referenced_by_objects().size();
                case filter_by::size:
                    return lhs.size < rhs.size;
                case filter_by::reloc_table_size:
                    return lhs.relocation_table_size < rhs.relocation_table_size;
                case filter_by::none:
                    assert( false && "what the hell did you do" );
            }
            assert( false );
            return false;
        } );
    }

    int run( int a_argc, char** a_argv )
    {
        cxxopts::Options options( "resource_db", "Find" );
        options.add_options()
            ( "operation", "The operation to perform", cxxopts::value< std::string >() )
            ( "f,file", "The resource db file to use", cxxopts::value< std::string >() )
            ( "filter", "Filter the output", cxxopts::value< std::string >() )
            ( "r,refs", "Show references" )
            ( "s,sort", "Sort the output", cxxopts::value< std::string >()->default_value( "id" ) )
            ( "h,help", "Print help" );
        options.parse_positional( {"operation", "file", "filter"} );
        options.positional_help( "<file> <filter>" );
        auto result = options.parse( a_argc, a_argv );
        if( result.contains( "help")
         || !result.contains( "file")
         || !result.contains( "filter") )
        {
            fmt::print( "{}\n", options.help() );
            return EXIT_FAILURE;
        }
        auto db = load_db( result["file"].as< std::string >() );
        const bool show_refs = result.contains( "refs");
        if( show_refs )
            db.add_resource_references();
        auto filter = result["filter"].as< std::string >();
        auto filters = parse_filter( filter );
        auto sort_by = k_filter_by_lookup.lookup_or( result["sort"].as< std::string >(), filter_by::none );
        std::vector< const cdc_lib::resource::resource* > sections_to_show{};
        for( const auto& section : db.iterate_resources() )
        {
            bool filter_pass = true;
            for( const auto& filter : filters )
            {
                if( !passes_filter( section.second, filter ) )
                {
                    filter_pass = false;
                    break;
                }
            }
            if( filter_pass )
                sections_to_show.push_back( &section.second );
        }
        sort( sections_to_show, sort_by );
        for( const auto& section : sections_to_show )
        {
            std::string refs_string = std::to_string( section->get_referenced_by_objects().size() );
            if( section->get_referenced_by_objects().size() == 1 )
                refs_string = section->get_referenced_by_objects()[0]->get_path();
            const auto& section_data = section->get_section_metadata();
            fmt::print( "id {:6}, type {:15}, rt {:2x}, size {:6x}, reloc {:4x}, refs {}\n",
                        section_data.id,
                        to_string( section_data.type ),
                        section_data.resource_type,
                        section_data.size,
                        section_data.relocation_table_size,
                        refs_string );
        }
        return EXIT_SUCCESS;
    }
}

namespace operation_find_references
{
    int run( int a_argc, char** a_argv )
    {
        cxxopts::Options options( "resource_db", "Find references" );
        options.add_options()
            ( "operation", "The operation to perform", cxxopts::value< std::string >() )
            ( "f,file", "The resource db file to use", cxxopts::value< std::string >() )
            ( "s,section", "The section id to search for", cxxopts::value< int >() )
            ( "t,type", "The type id to search for", cxxopts::value< std::string >() )
            ( "h,help", "Print help" );
        options.parse_positional( {"operation", "file", "type", "section"} );
        options.positional_help( "<file> <type> <section>" );
        auto result = options.parse( a_argc, a_argv );
        if( result.contains( "help") )
        {
            fmt::print( "{}\n", options.help() );
            return EXIT_FAILURE;
        }
        const auto section_type = string_to_section_type( result["type"].as< std::string >() );
        const auto section_id = static_cast< std::uint32_t >( result["section"].as< int >() );
        const auto section_guid = cdc_lib::resource::cooked_resource_guid{section_type, section_id};
        auto db = load_db( result["file"].as< std::string >() );
        if( !db.contains( section_guid ) )
        {
            fmt::print( "could not find section in database.\n" );
            return EXIT_FAILURE;
        }
		db.add_resource_references();
        const auto& section = db.at( section_guid );
        fmt::print( "section is referenced by {} objects\n", section.get_referenced_by_objects().size() );
        for( const auto& object : section.get_referenced_by_objects() )
        {
            const auto section_index = object->find_section_index( section.guid() );
            assert( section_index != std::nullopt );
            fmt::print( "referenced by object: {:64} as section {:5}\n", object->get_path(), *section_index );
        }
        return EXIT_SUCCESS;
    }
}

namespace operation_make_dtp_filelist
{
    constexpr std::uint32_t k_resource_type_soundplex = 0xd;
    
    int run( int a_argc, char** a_argv )
    {
        cxxopts::Options options( "resource_db", "Dump CSV" );
        options.add_options()
            ( "operation", "The operation to perform", cxxopts::value< std::string >() )
            ( "f,file", "The resource db file to use", cxxopts::value< std::string >() )
            ( "gamedir", "The game directory", cxxopts::value< std::string >() )
            ( "h,help", "Print help" );
        options.parse_positional( {"operation", "file", "gamedir"} );
        options.positional_help( "<file>" );
        auto result = options.parse( a_argc, a_argv );
        if( result.contains( "help") )
        {
            fmt::print( "{}\n", options.help() );
            return EXIT_FAILURE;
        }
        auto db = load_db( result["file"].as< std::string >() );

        std::vector< cdc_lib::resource::resource* > soundplexes;
        for( auto& section : db.iterate_resources() )
        {
            if( section.second.get_section_metadata().resource_type == k_resource_type_soundplex )
                soundplexes.push_back( &section.second );
        }
        std::ranges::sort( soundplexes, []( const auto& a_a, const auto& a_b ) { return a_a->guid().id < a_b->guid().id; } );

        const auto bigfile = result["gamedir"].as< std::string >() + "/bigfile.000.tiger";
        auto archive_stream = std::ifstream{bigfile, std::ios::binary};
        auto archive_ii = score::binary_io::create_input_interface( archive_stream );
        const auto archive = cdc_lib::file::load_tiger_archive( *archive_ii, bigfile );

        for( const auto& section : soundplexes )
        {
            section->load_sync();
            const auto find_single = []( const std::string& a_string, const std::string& a_substring )
            {
                const auto first_pos = a_string.find( a_substring );
                const auto last_pos = a_string.rfind( a_substring );
                if( first_pos == last_pos )
                    return first_pos;
                return std::string::npos;
            };
            const auto find_one_of = [find_single]( const std::string& a_string, const std::vector< std::string >& a_substrings )
            {
                for( const auto& substring : a_substrings )
                {
                    const auto pos = find_single( a_string, substring );
                    if( pos != std::string::npos )
                        return pos;
                }
                return std::string::npos;
            };
            // order is important here!
            // mp NEEDS to be last because of cases like "vo\act_01\amelias_ca*mp*\"
            auto path_pos = find_one_of( section->get_raw_data().value(), { "ambient\\",
                                                                            "music\\",
                                                                            "vo\\",
                                                                            "character\\",
                                                                            "event\\",
                                                                            "event_triggered\\",
                                                                            "object\\",
                                                                            "ui\\",
                                                                            "mp\\" } );
            if( path_pos == std::string::npos )
                fmt::print( "{},gr$\\audio\\snds\\<unknown>.snd\n", section->guid().id );
            else
            {
                std::string filename = section->get_raw_data().value().substr( path_pos );
                auto null = filename.find( '\0' );
                if( null != std::string::npos )
                    filename = filename.substr( 0, null );
                fmt::print( "{},gr$\\audio\\snds\\{}.snd\n", section->guid().id, filename );
            }
        }
        return EXIT_SUCCESS;
    }
}

namespace operation_make_wave_idmap
{
    constexpr std::uint32_t k_resource_type_soundplex = 0xd;
    
    int run( int a_argc, char** a_argv )
    {
        cxxopts::Options options( "resource_db", "Generate waves.ids" );
        options.add_options()
            ( "operation", "The operation to perform", cxxopts::value< std::string >() )
            ( "f,file", "The resource db file to use", cxxopts::value< std::string >() )
            ( "gamedir", "The game directory", cxxopts::value< std::string >() )
            ( "h,help", "Print help" );
        options.parse_positional( {"operation", "file", "gamedir"} );
        options.positional_help( "<file>" );
        auto result = options.parse( a_argc, a_argv );
        if( result.contains( "help") )
        {
            fmt::print( "{}\n", options.help() );
            return EXIT_FAILURE;
        }
        auto db = load_db( result["file"].as< std::string >() );
        db.init_archive_from_gamedir( result["gamedir"].as< std::string >() );
        db.add_resource_references();

        std::vector< cdc_lib::resource::resource* > waves;
        for( auto& section : db.iterate_resources() )
        {
            if( section.second.get_section_metadata().type == cdc_lib::resource::cooked_resolve_section_type::wave )
                waves.push_back( &section.second );
        }
        std::ranges::sort( waves, []( const auto& a_a, const auto& a_b ) { return a_a->guid().id < a_b->guid().id; } );

        for( const auto& wave : waves )
        {
            const auto strip_drmname = []( std::string& a_string )
            {
                const auto pos = a_string.find( ".drm" );
                if( pos != std::string::npos )
                    a_string = a_string.substr( 0, pos );
                if( a_string.starts_with( "pc-w\\" ) )
                    a_string = a_string.substr( 5 );
            };
            wave->load_sync();
            const auto data = wave->get_raw_data().value();
            auto ii = score::binary_io::create_input_interface( data );
            constexpr std::size_t k_name_offset = 0x42;
            ii->seek( k_name_offset );
            auto name = score::binary_io::read_c_string( *ii );
            fmt::print( "{},{}", wave->get_section_metadata().id, name );
            for( const auto& ob : wave->get_referenced_by_objects() )
            {
                std::string name{ob->get_path().data(), ob->get_path().size()};
                strip_drmname( name );
                fmt::print( ",{}", name );
            }
            fmt::print( "\n" );
        }
        return EXIT_SUCCESS;
    }
}

namespace operation_dump_sections_csv
{
    int run( int a_argc, char** a_argv )
    {
        cxxopts::Options options( "resource_db", "Dump CSV" );
        options.add_options()
            ( "operation", "The operation to perform", cxxopts::value< std::string >() )
            ( "f,file", "The resource db file to use", cxxopts::value< std::string >() )
            ( "o,outfile", "The output CSV file to create", cxxopts::value< std::string >()->default_value( "dump.csv" ) )
            ( "h,help", "Print help" );
        options.parse_positional( {"operation", "file"} );
        options.positional_help( "<file>" );
        auto result = options.parse( a_argc, a_argv );
        if( result.contains( "help") )
        {
            fmt::print( "{}\n", options.help() );
            return EXIT_FAILURE;
        }
        const auto filename = result["file"].as< std::string >();
        auto db = load_db( filename );
        std::ofstream out{result["outfile"].as< std::string >()};
        out.exceptions( std::ios::badbit | std::ios::eofbit | std::ios::failbit );
        fmt::print( out, "id,type,resource_type,referenced_by\n" );
        for( const auto& section : db.iterate_resources() )
        {
            fmt::print( out,
                        "{},{},{},{}\n",
                        section.first.id,
                        to_string( section.first.type ),
                        section.second.get_section_metadata().resource_type,
                        section.second.get_referenced_by_objects().size() );
        }
        return EXIT_SUCCESS;
    }
}

namespace operation_dump_section_datas
{
    int run( int a_argc, char** a_argv )
    {
        cxxopts::Options options( "resource_db", "Generate waves.ids" );
        options.add_options()
            ( "operation", "The operation to perform", cxxopts::value< std::string >() )
            ( "f,file", "The resource db file to use", cxxopts::value< std::string >() )
            ( "gamedir", "The game directory", cxxopts::value< std::string >() )
            ( "o,outdir", "Directory to output to", cxxopts::value< std::string >() )
            ( "h,help", "Print help" );
        options.parse_positional( {"operation", "file", "gamedir", "outdir"} );
        options.positional_help( "<file> <gamedir> <outdir>" );
        auto result = options.parse( a_argc, a_argv );
        if( result.contains( "help") )
        {
            fmt::print( "{}\n", options.help() );
            return EXIT_FAILURE;
        }
        auto db = load_db( result["file"].as< std::string >() );
        db.init_archive_from_gamedir( result["gamedir"].as< std::string >() );
        const auto odir = result["outdir"].as< std::string >();

        std::vector< cdc_lib::resource::resource* > waves;
        for( auto& section : db.iterate_resources() )
        {
            if( section.first.type == cdc_lib::resource::cooked_resolve_section_type::dtp )
            {
                section.second.load_sync();
                const auto data = section.second.get_raw_data().value();
                const auto id = section.first.id;
                std::ofstream out{fmt::format("{}/{}.dtp", odir, id)};
                if( !out.good() )
                {
                    fmt::print("Failed to write {}/{}.dtp\n", odir, id);
                }
                else
                {
                    out.write( data.data(), data.size() );
                }
            }
        }
        return EXIT_SUCCESS;
    }
}

void show_global_help()
{
    fmt::print( "Usage: resource_db <operation>\n" );
    fmt::print( "Operations:\n" );
    fmt::print( "  create [build]\n" );
    fmt::print( "  find-references [findref]\n" );
    fmt::print( "  find\n" );
    fmt::print( "  dump-sections-csv [section2csv]\n" );
    fmt::print( "  makedtplist\n" );
    fmt::print( "  makewaveids\n" );
    fmt::print( "  dumpall\n" );
}

int main( int argc, char** argv )
try
{
    if( argc < 2 )
    {
        show_global_help();
        return EXIT_FAILURE;
    }
    // NOLINTNEXTLINE(cppcoreguidelines-pro-bounds-pointer-arithmetic)
    std::string operation = argv[1];
    if( operation == "create" || operation == "build" )
        return operation_create::run( argc, argv );
    if( operation == "find" )
        return operation_find::run( argc, argv );
    if( operation == "find-references" || operation == "findref" )
        return operation_find_references::run( argc, argv );
    if( operation == "dump-sections-csv" || operation == "section2csv" )
        return operation_dump_sections_csv::run( argc, argv );
    if( operation == "makedtplist" )
        return operation_make_dtp_filelist::run( argc, argv );
    if( operation == "makewaveids" )
        return operation_make_wave_idmap::run( argc, argv );
    if( operation == "dumpall" )
        return operation_dump_section_datas::run( argc, argv );

    show_global_help();
    return EXIT_FAILURE;
}
catch( std::exception& e )
{
	fmt::print( "{}\n", e.what() );
}
