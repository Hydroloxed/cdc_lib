#ifndef CDC_LIB_FILE_ARCHIVE_COMPRESSION_H
#define CDC_LIB_FILE_ARCHIVE_COMPRESSION_H
#include <score/binary_io/binary_io.h>

namespace cdc_lib::file
{
[[nodiscard]] bool is_cdrm(score::binary_io::input_interface& a_input);
[[nodiscard]] std::string
decompress_cdrm(score::binary_io::input_interface& a_input);
} // namespace cdc_lib::file

#endif
