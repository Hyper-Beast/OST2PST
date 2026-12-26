// Generated synthetic corpus only; no mailbox bytes are committed.
#include <cstdio>
#include <filesystem>
#include <fstream>

#include "ost2pst/ltp/ltp_read.h"
#include "ost2pst/msg/mailbox.h"
#include "ost2pst/writer/content.h"

int wmain(int argc, wchar_t** argv) {
    if (argc == 3 && std::wstring(argv[2]) == L"--dense-index") {
        namespace writer = ost2pst::writer;
        auto scaffold = writer::build_scaffold_plan({{u"DenseIndex"}}, {}, 1028, 65537, 32768);
        if (!scaffold.ok())
            return 1;
        auto plan = std::move(scaffold.take().plan);
        // Empty internal nodes exercise NBT accounting without writing gigabytes of payload.
        for (uint32_t i = 0; i < 350000; ++i)
            plan.nodes.push_back({0x01000001u + 32 * i, 0, {}, {}});
        auto built = writer::write_store(plan);
        if (!built.ok())
            return 1;
        const auto& bytes = built.value().bytes;
        std::ofstream out(std::filesystem::path(argv[1]), std::ios::binary);
        out.write(reinterpret_cast<const char*>(bytes.data()), static_cast<std::streamsize>(bytes.size()));
        out.close();
        return out ? 0 : 1;
    }
    if (argc != 2 && argc != 4)
        return 1;
    const bool corrupt = argc == 4 && std::wstring(argv[2]) == L"--incomplete";
    const bool varied = argc == 4 && std::wstring(argv[2]) == L"--varied";
    const bool duplicate = argc == 4 && std::wstring(argv[2]) == L"--archive-duplicate";
    const bool long_folder = argc == 4 && std::wstring(argv[2]) == L"--long-folder";
    const bool metadata = long_folder || (argc == 4 && std::wstring(argv[2]) == L"--metadata");
    const bool conversation = argc == 4 && std::wstring(argv[2]) == L"--conversation";
    const bool ole = argc == 4 && std::wstring(argv[2]) == L"--ole-attachment";
    const bool attachment_metadata = argc == 4 && std::wstring(argv[2]) == L"--attachment-metadata";
    const bool complete =
        argc == 4 && (std::wstring(argv[2]) == L"--complete" || corrupt || varied || duplicate ||
                      metadata || conversation || attachment_metadata || ole);
    if (argc == 4 && !complete)
        return 1;
    const int count = complete ? _wtoi(argv[3]) : 1;
    if (count < 1 || count > (conversation ? 12000 : 10000))
        return 1;
    namespace writer = ost2pst::writer;
    writer::StoreRequest request;
    request.named_properties.push_back({u"M7SyntheticProperty"});
    writer::ContentFolder folder;
    folder.name = u"M7 synthetic corpus";
    folder.parent_nid = writer::kNidIpmsubtree;
    writer::ContentMessage message;
    const auto text = [](const std::u16string& s) {
        std::vector<uint8_t> v;
        for (auto c : s) {
            v.push_back(static_cast<uint8_t>(c));
            v.push_back(static_cast<uint8_t>(c >> 8));
        }
        return v;
    };
    if (complete) {
        message.properties = {{0x001A, 0x001F, text(u"IPM.Note")},
                              {0x0E07, 0x0003, {1, 0, 0, 0}},
                              {0x0E08, 0x0003, {0, 0, 2, 0}},
                              {0x0E17, 0x0003, {0, 0, 0, 0}},
                              {0x3007, 0x0040, std::vector<uint8_t>(8, 0x30)},
                              {0x3008, 0x0040, std::vector<uint8_t>(8, 0x31)},
                              {0x300B, 0x0102, std::vector<uint8_t>(16, 0x40)},
                              {0x0037, 0x001F, text(u"Synthetic GUI item")}};
    }
    // [MS-PST] 2.3.3.2: a Unicode PC value, large enough to require several data blocks.
    writer::ContentProperty body;
    body.prop_id = 0x1000;
    body.prop_type = 0x001F;
    body.value.resize(24000);
    for (size_t i = 0; i < body.value.size(); i += 2)
        body.value[i] = 'A';
    message.properties.push_back(std::move(body));
    writer::ContentAttachment attachment;
    attachment.has_payload = true;
    attachment.payload.resize(12000, 0x5A);
    if (complete)
        attachment.properties = {{0x3705, 0x0003, {1, 0, 0, 0}},
                                 {0x3707, 0x001F, text(u"synthetic.bin")}};
    message.attachment_objects.push_back(std::move(attachment));
    message.attachments.rows.push_back({});
    if (conversation) {
        folder.properties.push_back({0x3613, 0x001F, text(u"IPF.Note")});
        message.attachment_objects.clear();
        message.attachments.rows.clear();
        message.properties.pop_back(); // No synthetic body subnode.
    }
    if (metadata) {
        folder.properties.push_back({0x3613, 0x001F, text(u"IPF.Note")});
        if (long_folder)
            folder.name = std::u16string(1023, u'f') + u"Z";
        folder.properties.push_back({0x0E38, 3, {1, 0, 0, 0}});
        folder.properties.push_back({0x0E30, 0x0102, {0x11, 0x22, 0x33, 0x44, 0x55, 0x66}});
        folder.properties.push_back(
            {0x0E33, 0x0014, {0x01, 0x02, 0x03, 0x04, 0x05, 0x06, 0x07, 0x08}});
        folder.properties.push_back({0x0E34, 0x0102, {0xAA, 0xBB, 0xCC, 0xDD}});
    }
    for (int i = 0; i < count; ++i) {
        folder.messages.push_back(message);
        if (duplicate) {
            auto& recipients = folder.messages.back().recipients;
            recipients.columns = {{0x3001001f}, {0x0fff0102}, {0x0c150003}};
            recipients.rows = {{1, {{0x3001001f, text(u"Example")},
                                    {0x0fff0102, std::vector<uint8_t>(24, i == 2 ? 2 : 1)},
                                    {0x0c150003, {1, 0, 0, 0}}}}};
        }
        if (ole) {
            // Exercise storage and row projection with opaque synthetic bytes. No OLE server
            // or application is needed to read or write a method-6 PtypObject.
            auto& part = folder.messages.back().attachment_objects.front();
            part.has_payload = false;
            part.has_object_payload = true;
            part.properties[0].value[0] = 6;
            part.properties.push_back({0x0E20, 3, {1, 0, 0, 0}});
            if (i == 1)
                part.payload.clear();
            if (i == 2)
                part.payload.resize(57);
        }
        if (attachment_metadata) {
            auto& item = folder.messages.back();
            auto& part = item.attachment_objects.front();
            auto& row = item.attachments.rows.front();
            if (i < 3) {
                item.attachments.columns.push_back({0x370E001F});
                if (i == 0)
                    row.cells.push_back({0x370E001F, text(u"application/pdf")});
                if (i == 1) {
                    part.properties.push_back({0x370E, 0x001F, text(u"image/png")});
                    row.cells.push_back({0x370E001F, text(u"stale")});
                }
                if (i == 2)
                    row.cells.push_back({0x370E001F, {}, true});
            } else if (i == 18) {
                // Same first data block, then a different tail. The last
                // attachment repeats the first projection in the same message.
                item.attachments.columns.push_back({0x3707001F});
                part.properties[1].value = text(std::u16string(5000, u'X'));
                auto alternate = part;
                alternate.properties[1].value[9998] = 'Y';
                auto repeat = part;
                item.attachment_objects.push_back(std::move(alternate));
                item.attachment_objects.push_back(std::move(repeat));
                item.attachments.rows.resize(3);
            } else {
                constexpr size_t lengths[] = {1023, 1024, 1790, 1791, 5000};
                const size_t n = lengths[(i - 3) % 5];
                const uint16_t id = i < 8 ? 0x3707 : i < 13 ? 0x3704 : 0x370E;
                item.attachments.columns.push_back({(uint32_t{id} << 16) | 0x001F});
                part.properties[1] = {id, 0x001F, text(std::u16string(n, char16_t(u'A' + i % 26)))};
            }
        }
        if (conversation) {
            // Microsoft MAPI "Tracking Conversations": 22-byte header, 5 bytes per reply.
            constexpr size_t lengths[] = {22, 2042, 2047, 2052, 2712, 2712, 22, 3577, 3582};
            const auto length = i < 9 ? lengths[i] : 22;
            std::vector<uint8_t> index(length);
            index[0] = 1;
            index[1] = 1;
            index[2] = 0xDB;
            for (size_t j = 3; j < 22; ++j)
                index[j] = static_cast<uint8_t>(i + j);
            for (size_t j = 22; j < length; j += 5) {
                index[j + 2] = static_cast<uint8_t>(j >> 8);
                index[j + 3] = static_cast<uint8_t>(j);
                index[j + 4] = static_cast<uint8_t>(j * 19);
            }
            auto& props = folder.messages.back().properties;
            props.push_back({0x0071, 0x0102, std::move(index)});
            if (i == 5 || i == 6) {
                props.push_back({0x007D, 0x001F, text(std::u16string(29628, u'a'))});
                props.push_back({0x1039, 0x001F, text(std::u16string(24209, u'b'))});
            }
        }
        if (metadata) {
            auto& item = folder.messages.back();
            auto& part = item.attachment_objects.front();
            part.properties.push_back({0x0E20, 3, {1, 0, 0, 0}});
            if (i == 0 || i == 1) {
                part.properties[0].value[0] = 5;
                part.has_payload = false;
                part.payload.clear();
                part.has_embedded = true;
                part.embedded = message;
                if (i == 0) {
                    part.embedded.attachment_objects.clear();
                    part.embedded.attachments.rows.clear();
                }
            } else if (i == 2 || i == 3) {
                part.has_payload = false;
                part.payload.clear();
                if (i == 3)
                    part.properties.push_back({0x3701, 0x0102, {}});
            } else if (i == 4) {
                item.attachments.columns.push_back({0x3704001F});
                item.attachments.rows[0].cells.push_back({0x3704001F, text(u"row.bin")});
            } else if (i == 5) {
                item.properties.erase(item.properties.begin() + 2); // missing PR_MESSAGE_SIZE
            } else if (i == 6) {
                item.attachments.columns.push_back({0x3707001F});
                item.attachments.rows[0].cells.push_back({0x3707001F, text(u"different.bin")});
                part.properties.push_back({0x370E, 0x001F, text(u"application/pdf")});
                part.properties.push_back({0x7FFE, 0x000B, {1, 0, 0, 0}});
                item.attachments.columns.push_back({0x370E001F});
                item.attachments.columns.push_back({0x7FFE000B});
                item.attachments.rows[0].cells.push_back({0x370E001F, text(u"text/plain")});
                item.attachments.rows[0].cells.push_back({0x7FFE000B, {0}});
            } else if (i >= 7 && i < 10) {
                // Keep the full source subject intact in both the PC and Contents Table.
                const size_t lengths[] = {1023, 1024, 5000};
                item.properties[7].value = text(std::u16string(lengths[i - 7], u'x'));
            }
        }
        if (varied) {
            auto& item = folder.messages.back();
            item.properties.back().value.resize(20 + 2 * (i % 30));
            item.properties[6].value[0] = static_cast<uint8_t>(i);
            item.properties[6].value[1] = static_cast<uint8_t>(i >> 8);
            auto& part = item.attachment_objects.front();
            part.properties.push_back({0x0E20, 3, {1, 0, 0, 0}});
            part.properties.push_back({0x3704, 0x1F, text(u"file.bin")});
            if (i % 2 == 0)
                part.properties.push_back({0x7FFE, 0x000B, {1, 0, 0, 0}});
            if (i % 3 == 0)
                part.properties.push_back({0x370E, 0x001F, text(u"application/octet-stream")});
            part.payload.resize(1 + (i * 1723) % 32000, 0x45);
            if (i % 5 == 0) {
                item.attachment_objects.clear();
                item.attachments.rows.clear();
                item.properties[1].value[0] = 17;
            }
        }
    }
    request.folders.push_back(std::move(folder));
    auto built = writer::build_store(request);
    if (!built.ok()) {
        std::fprintf(stderr, "%s\n", ost2pst::util::format_error(built.error()).c_str());
        return 1;
    }
    const auto& image = built.value().image;
    std::ofstream out(std::filesystem::path(argv[1]), std::ios::binary);
    out.write(reinterpret_cast<const char*>(image.bytes.data()),
              static_cast<std::streamsize>(image.bytes.size()));
    out.close();
    if (!out)
        return 1;
    if (corrupt) {
        uint64_t bid = 0;
        {
            auto file = ost2pst::util::FileReader::open(argv[1]);
            if (!file.ok())
                return 1;
            ost2pst::ltp::LtpReadOptions options;
            options.scan_blocks = false;
            options.build_folders = false;
            auto read = ost2pst::ltp::read_ltp(file.value(), options);
            if (!read.ok())
                return 1;
            auto manifest = ost2pst::msg::build_mailbox_manifest(read.value());
            if (!manifest.ok() || manifest.value().items.empty())
                return 1;
            auto node = read.value().nodes.node(manifest.value().items.front().source_nid);
            if (!node.ok())
                return 1;
            bid = node.value().bid_data;
        }
        bool changed = false;
        std::fstream damaged(std::filesystem::path(argv[1]),
                             std::ios::binary | std::ios::in | std::ios::out);
        for (const auto& block : image.blocks)
            if (block.bid == bid) {
                damaged.seekp(static_cast<std::streamoff>(block.ib + 3));
                // Deliberately leave a bad CRC on one item, retaining a readable source index.
                damaged.put(static_cast<char>(image.bytes[block.ib + 3] ^ 0x40));
                changed = true;
            }
        if (!changed || !damaged)
            return 1;
    }
    // Layout metadata from the writer itself, used to cut inside block bodies/trailers.
    std::printf("{\"bbt\":%llu,\"nbt\":%llu,\"blocks\":[",
                static_cast<unsigned long long>(image.bbt_root_ib),
                static_cast<unsigned long long>(image.nbt_root_ib));
    bool first = true;
    for (const auto& block : image.blocks) {
        std::printf("%s{\"ib\":%llu,\"cb\":%u}", first ? "" : ",",
                    static_cast<unsigned long long>(block.ib), static_cast<unsigned>(block.cb));
        first = false;
    }
    std::printf("]}\n");
    return 0;
}
