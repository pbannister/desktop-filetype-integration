#include "util/zip_reader.h"

#include "util/text.h"

#include <sys/stat.h>
#include <zlib.h>

#include <cstring>
#include <sstream>

namespace filetype::util {

namespace {

constexpr std::uint32_t SIGNATURE_LOCAL = 0x04034b50U;
constexpr std::uint32_t SIGNATURE_CENTRAL = 0x02014b50U;
constexpr std::uint32_t SIGNATURE_END = 0x06054b50U;
constexpr std::size_t END_MINIMUM = 22;
constexpr std::size_t END_SEARCH = END_MINIMUM + 65535;

std::uint16_t read_u16(const std::string &s_data, std::size_t u_at) {
    return static_cast<std::uint16_t>(
        static_cast<unsigned char>(s_data[u_at]) |
        (static_cast<std::uint16_t>(static_cast<unsigned char>(s_data[u_at + 1])) << 8));
}

std::uint32_t read_u32(const std::string &s_data, std::size_t u_at) {
    return static_cast<std::uint32_t>(static_cast<unsigned char>(s_data[u_at])) |
           (static_cast<std::uint32_t>(static_cast<unsigned char>(s_data[u_at + 1])) << 8) |
           (static_cast<std::uint32_t>(static_cast<unsigned char>(s_data[u_at + 2])) << 16) |
           (static_cast<std::uint32_t>(static_cast<unsigned char>(s_data[u_at + 3])) << 24);
}

bool range_ok(std::size_t u_size, std::size_t u_at, std::size_t u_want) {
    return u_at <= u_size && u_want <= u_size - u_at;
}

bool inflate_raw(const std::string &s_input, std::uint64_t u_size_expected,
                 std::string &s_output, std::string &s_error) {
    if (1024 * 1024 < u_size_expected) {
        s_error = "member is too large to extract";
        return false;
    }
    s_output.assign(static_cast<std::size_t>(u_size_expected), '\0');
    z_stream o_stream{};
    o_stream.next_in = reinterpret_cast<Bytef *>(const_cast<char *>(s_input.data()));
    o_stream.avail_in = static_cast<uInt>(s_input.size());
    o_stream.next_out = reinterpret_cast<Bytef *>(s_output.data());
    o_stream.avail_out = static_cast<uInt>(s_output.size());
    if (Z_OK != inflateInit2(&o_stream, -MAX_WBITS)) {
        s_error = "cannot start the deflate decoder";
        return false;
    }
    const int i_result = inflate(&o_stream, Z_FINISH);
    const bool b_trailing = 0 != o_stream.avail_in;
    inflateEnd(&o_stream);
    if (Z_STREAM_END != i_result) {
        s_error = "deflate stream did not end cleanly";
        return false;
    }
    if (b_trailing) {
        s_error = "deflate stream has trailing data";
        return false;
    }
    if (static_cast<std::uint64_t>(o_stream.total_out) != u_size_expected) {
        s_error = "deflate stream produced the wrong number of bytes";
        return false;
    }
    return true;
}

}  // namespace

bool zip_archive_c::load_file_bounded(const std::string &s_path,
                                      std::uint64_t u_max_bytes,
                                      std::size_t u_max_members,
                                      std::string &s_error) {
    struct stat o_status;
    if (0 != ::stat(s_path.c_str(), &o_status)) {
        s_error = "cannot stat " + s_path;
        return false;
    }
    if (!S_ISREG(o_status.st_mode)) {
        s_error = "archive is not a regular file";
        return false;
    }
    if (0 > o_status.st_size ||
        u_max_bytes < static_cast<std::uint64_t>(o_status.st_size)) {
        s_error = "archive is too large";
        return false;
    }
    std::string s_data;
    bool b_ok = false;
    s_data = read_text_file(s_path, b_ok);
    if (!b_ok) {
        s_error = "cannot read " + s_path;
        return false;
    }
    if (u_max_bytes < s_data.size()) {
        s_error = "archive is too large";
        return false;
    }
    return load_bytes(s_data, u_max_members, s_error);
}

bool zip_archive_c::load_bytes(const std::string &s_data, std::size_t u_max_members,
                               std::string &s_error) {
    s_data_ = s_data;
    o_entries_.clear();
    s_error.clear();
    if (!range_ok(s_data_.size(), 0, 4) ||
        (SIGNATURE_LOCAL != read_u32(s_data_, 0) && SIGNATURE_END != read_u32(s_data_, 0))) {
        s_error = "not a ZIP archive";
        return false;
    }
    std::size_t u_end = 0;
    bool b_found = false;
    const std::size_t u_earliest =
        (END_SEARCH < s_data_.size()) ? (s_data_.size() - END_SEARCH) : 0;
    if (END_MINIMUM > s_data_.size()) {
        s_error = "archive is too short";
        return false;
    }
    for (std::size_t u_scan = s_data_.size() - END_MINIMUM + 1; u_scan-- > u_earliest;) {
        if (SIGNATURE_END != read_u32(s_data_, u_scan)) {
            continue;
        }
        const std::uint16_t u_comment_length = read_u16(s_data_, u_scan + 20);
        if (u_scan + END_MINIMUM + u_comment_length != s_data_.size()) {
            continue;
        }
        u_end = u_scan;
        b_found = true;
        break;
    }
    if (!b_found || !range_ok(s_data_.size(), u_end, END_MINIMUM)) {
        s_error = "no end-of-central-directory record";
        return false;
    }
    const std::uint16_t u_disk = read_u16(s_data_, u_end + 4);
    const std::uint16_t u_directory_disk = read_u16(s_data_, u_end + 6);
    const std::uint16_t u_disk_count = read_u16(s_data_, u_end + 8);
    const std::uint16_t u_count = read_u16(s_data_, u_end + 10);
    const std::uint32_t u_size_directory = read_u32(s_data_, u_end + 12);
    const std::uint32_t u_offset_directory = read_u32(s_data_, u_end + 16);
    if (0xffff == u_count || 0xffffffffU == u_size_directory ||
        0xffffffffU == u_offset_directory) {
        s_error = "ZIP64 archives are not supported";
        return false;
    }
    if (0 != u_disk || 0 != u_directory_disk) {
        s_error = "multi-disk ZIP archives are not supported";
        return false;
    }
    if (u_disk_count != u_count) {
        s_error = "ZIP entry counts do not match";
        return false;
    }
    if (u_max_members < u_count) {
        s_error = "archive has too many members";
        return false;
    }
    if (!range_ok(s_data_.size(), u_offset_directory, u_size_directory)) {
        s_error = "the central directory runs past the end of the file";
        return false;
    }
    const std::size_t u_directory_end =
        static_cast<std::size_t>(u_offset_directory) + u_size_directory;
    if (u_directory_end > u_end) {
        s_error = "the central directory overlaps the end record";
        return false;
    }
    std::size_t u_at = u_offset_directory;
    for (std::uint16_t u_index = 0; u_index < u_count; ++u_index) {
        if (!range_ok(u_directory_end, u_at, 46) ||
            SIGNATURE_CENTRAL != read_u32(s_data_, u_at)) {
            s_error = "the central directory is malformed";
            return false;
        }
        zip_entry_o o_entry;
        o_entry.u_flags = read_u16(s_data_, u_at + 8);
        o_entry.u_method = read_u16(s_data_, u_at + 10);
        o_entry.u_crc32 = read_u32(s_data_, u_at + 16);
        o_entry.u_size_compressed = read_u32(s_data_, u_at + 20);
        o_entry.u_size_uncompressed = read_u32(s_data_, u_at + 24);
        const std::uint16_t u_size_name = read_u16(s_data_, u_at + 28);
        const std::uint16_t u_size_extra = read_u16(s_data_, u_at + 30);
        const std::uint16_t u_size_comment = read_u16(s_data_, u_at + 32);
        o_entry.u_offset_local = read_u32(s_data_, u_at + 42);
        const std::size_t u_record_size = 46 + static_cast<std::size_t>(u_size_name) +
                                          static_cast<std::size_t>(u_size_extra) +
                                          static_cast<std::size_t>(u_size_comment);
        if (!range_ok(u_directory_end, u_at, u_record_size)) {
            s_error = "a central directory record runs past the declared directory";
            return false;
        }
        o_entry.s_name = s_data_.substr(u_at + 46, u_size_name);
        if (0xffffffffU == o_entry.u_size_compressed ||
            0xffffffffU == o_entry.u_size_uncompressed ||
            0xffffffffU == o_entry.u_offset_local) {
            s_error = "ZIP64 members are not supported";
            return false;
        }
        o_entries_.push_back(o_entry);
        u_at += u_record_size;
    }
    if (u_at != u_directory_end) {
        s_error = "the central directory has trailing data";
        return false;
    }
    return true;
}

const std::vector<zip_entry_o> &zip_archive_c::entries() const {
    return o_entries_;
}

const zip_entry_o *zip_archive_c::find(const std::string &s_name) const {
    for (const zip_entry_o &o_entry : o_entries_) {
        if (o_entry.s_name == s_name) {
            return &o_entry;
        }
    }
    return nullptr;
}

bool zip_archive_c::extract(const zip_entry_o &o_entry, std::string &s_out,
                            std::string &s_error) const {
    if (0 != (o_entry.u_flags & 0x1)) {
        s_error = "encrypted members are not supported";
        return false;
    }
    const std::size_t u_local = static_cast<std::size_t>(o_entry.u_offset_local);
    if (!range_ok(s_data_.size(), u_local, 30) ||
        SIGNATURE_LOCAL != read_u32(s_data_, u_local)) {
        s_error = "the local header is malformed";
        return false;
    }
    const std::uint16_t u_local_flags = read_u16(s_data_, u_local + 6);
    if (u_local_flags != o_entry.u_flags) {
        s_error = "the local header flags do not match the central directory";
        return false;
    }
    const std::uint16_t u_local_method = read_u16(s_data_, u_local + 8);
    if (u_local_method != o_entry.u_method) {
        s_error = "the local header compression method does not match the central directory";
        return false;
    }
    const std::uint16_t u_size_name = read_u16(s_data_, u_local + 26);
    const std::uint16_t u_size_extra = read_u16(s_data_, u_local + 28);
    const std::size_t u_local_name = u_local + 30;
    if (!range_ok(s_data_.size(), u_local_name, u_size_name)) {
        s_error = "the local header name runs past the end of the file";
        return false;
    }
    if (0 != s_data_.compare(u_local_name, u_size_name, o_entry.s_name)) {
        s_error = "the local header name does not match the central directory";
        return false;
    }
    if (0 == (o_entry.u_flags & 0x8)) {
        const std::uint32_t u_local_crc = read_u32(s_data_, u_local + 14);
        if (u_local_crc != o_entry.u_crc32) {
            s_error = "the local header checksum does not match the central directory";
            return false;
        }
        const std::uint32_t u_local_compressed = read_u32(s_data_, u_local + 18);
        const std::uint32_t u_local_uncompressed = read_u32(s_data_, u_local + 22);
        if (u_local_compressed != o_entry.u_size_compressed ||
            u_local_uncompressed != o_entry.u_size_uncompressed) {
            s_error = "the local header sizes do not match the central directory";
            return false;
        }
    }
    const std::size_t u_data = u_local_name + u_size_name + u_size_extra;
    const std::size_t u_size_compressed = static_cast<std::size_t>(o_entry.u_size_compressed);
    if (!range_ok(s_data_.size(), u_data, u_size_compressed)) {
        s_error = "the member data runs past the end of the file";
        return false;
    }
    const std::string s_compressed = s_data_.substr(u_data, u_size_compressed);
    if (0 == o_entry.u_method) {
        if (o_entry.u_size_compressed != o_entry.u_size_uncompressed) {
            s_error = "stored member sizes do not match";
            return false;
        }
        s_out = s_compressed;
    } else if (8 == o_entry.u_method) {
        if (!inflate_raw(s_compressed, o_entry.u_size_uncompressed, s_out, s_error)) {
            return false;
        }
    } else {
        s_error = "unsupported compression method";
        return false;
    }
    const uLong u_initial = ::crc32(0L, Z_NULL, 0);
    const uLong u_actual =
        ::crc32(u_initial, reinterpret_cast<const Bytef *>(s_out.data()),
                static_cast<uInt>(s_out.size()));
    if (static_cast<std::uint32_t>(u_actual) != o_entry.u_crc32) {
        s_error = "the member checksum does not match";
        return false;
    }
    return true;
}

}  // namespace filetype::util
