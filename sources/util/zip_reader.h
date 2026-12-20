#pragma once

#include <cstdint>
#include <string>
#include <vector>

namespace filetype::util {

struct zip_entry_o {
    std::string s_name;
    std::uint16_t u_method = 0;
    std::uint16_t u_flags = 0;
    std::uint32_t u_crc32 = 0;
    std::uint64_t u_size_compressed = 0;
    std::uint64_t u_size_uncompressed = 0;
    std::uint64_t u_offset_local = 0;
};

// Read-only ZIP directory reader. It never writes files; extraction is only
// used for the small `mimetype` member of a container clue, with a size cap
// enforced by the caller.
class zip_archive_c {
public:
    bool load_file_bounded(const std::string &s_path, std::uint64_t u_max_bytes,
                           std::size_t u_max_members, std::string &s_error);
    bool load_bytes(const std::string &s_data, std::size_t u_max_members,
                    std::string &s_error);

    const std::vector<zip_entry_o> &entries() const;
    const zip_entry_o *find(const std::string &s_name) const;
    bool extract(const zip_entry_o &o_entry, std::string &s_out, std::string &s_error) const;

private:
    std::string s_data_;
    std::vector<zip_entry_o> o_entries_;
};

}  // namespace filetype::util
