#include "zip_writer.h"
#include <zlib.h>
#include <limits>

namespace glcpp
{
    ZipWriter::ZipWriter(const std::filesystem::path &path) : stream_(path, std::ios::binary) {}
    void ZipWriter::u16(uint16_t v) { stream_.put(char(v)); stream_.put(char(v >> 8)); }
    void ZipWriter::u32(uint32_t v) { u16(uint16_t(v)); u16(uint16_t(v >> 16)); }

    bool ZipWriter::add(const std::string &name, const std::vector<unsigned char> &data)
    {
        if (!stream_ || name.size() > 65535 || entries_.size() >= 65535 ||
            data.size() > std::numeric_limits<uint32_t>::max()) return false;
        auto offset = stream_.tellp();
        if (offset < 0 || uint64_t(offset) > UINT32_MAX) return false;
        z_stream z{};
        if (deflateInit2(&z, Z_DEFAULT_COMPRESSION, Z_DEFLATED, -MAX_WBITS, 8, Z_DEFAULT_STRATEGY) != Z_OK)
            return false;
        std::vector<unsigned char> compressed(deflateBound(&z, static_cast<uLong>(data.size())));
        z.next_in = const_cast<Bytef *>(data.data());
        z.avail_in = static_cast<uInt>(data.size());
        z.next_out = compressed.data();
        z.avail_out = static_cast<uInt>(compressed.size());
        int status = deflate(&z, Z_FINISH);
        auto size = z.total_out;
        deflateEnd(&z);
        if (status != Z_STREAM_END || size > UINT32_MAX) return false;
        compressed.resize(size);
        Entry e{name, static_cast<uint32_t>(crc32(0, data.data(), static_cast<uInt>(data.size()))),
                static_cast<uint32_t>(size), static_cast<uint32_t>(data.size()), static_cast<uint32_t>(offset)};
        u32(0x04034b50); u16(20); u16(0x0800); u16(8); u16(0); u16(0x21);
        u32(e.crc); u32(e.compressed); u32(e.size); u16(static_cast<uint16_t>(name.size())); u16(0);
        stream_.write(name.data(), name.size());
        stream_.write(reinterpret_cast<const char *>(compressed.data()), compressed.size());
        entries_.push_back(e);
        return stream_.good();
    }

    bool ZipWriter::finish()
    {
        auto start = stream_.tellp();
        if (start < 0 || uint64_t(start) > UINT32_MAX) return false;
        for (const auto &e : entries_)
        {
            u32(0x02014b50); u16(20); u16(20); u16(0x0800); u16(8); u16(0); u16(0x21);
            u32(e.crc); u32(e.compressed); u32(e.size); u16(static_cast<uint16_t>(e.name.size()));
            u16(0); u16(0); u16(0); u16(0); u32(0); u32(e.offset);
            stream_.write(e.name.data(), e.name.size());
        }
        auto end = stream_.tellp();
        if (end < start || uint64_t(end - start) > UINT32_MAX) return false;
        u32(0x06054b50); u16(0); u16(0); u16(static_cast<uint16_t>(entries_.size()));
        u16(static_cast<uint16_t>(entries_.size())); u32(static_cast<uint32_t>(end - start));
        u32(static_cast<uint32_t>(start)); u16(0);
        stream_.flush();
        return stream_.good();
    }
}
