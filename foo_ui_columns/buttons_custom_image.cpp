#include "pch.h"
#include "buttons.h"

namespace cui::toolbars::buttons {

namespace {

void validate_image_name(const pfc::string& name)
{
    if (name.is_empty() || pfc::io::path::validateFileName(name) != name)
        throw exception_io_data();
}

} // namespace

CustomImageContentType CustomImage::content_type() const
{
    const auto extension = string_extension(m_path);

    if (!_stricmp(extension, "ico"))
        return CustomImageContentType::Ico;

    if (!_stricmp(extension, "svg"))
        return CustomImageContentType::Svg;

    return CustomImageContentType::Other;
}

pfc::string8 CustomImage::get_path() const
{
    pfc::string8 full_path;

    bool b_absolute = string_find_first(m_path, ':') != pfc_infinite
        || (m_path.length() > 1 && m_path.get_ptr()[0] == '\\' && m_path.get_ptr()[1] == '\\');
    bool b_relative_to_drive = !b_absolute && m_path.get_ptr()[0] == '\\';

    pfc::string8 fb2kexe;
    uGetModuleFileName(nullptr, fb2kexe);

    if (b_relative_to_drive) {
        size_t index_colon = fb2kexe.find_first(':');
        if (index_colon != pfc_infinite)
            full_path.add_string(fb2kexe.get_ptr(), index_colon + 1);
    } else if (!b_absolute)
        full_path << string_directory(fb2kexe) << "\\";
    full_path += m_path;

    return full_path;
}
void CustomImage::write(stream_writer* out, abort_callback& p_abort) const
{
    out->write_string(m_path, p_abort);
    out->write_lendian_t(m_mask_type, p_abort);
    if (m_mask_type == uie::MASK_BITMAP) {
        out->write_string(m_mask_path, p_abort);
    } else if (m_mask_type == uie::MASK_COLOUR)
        out->write_lendian_t(m_mask_colour, p_abort);
}
void CustomImage::read(ConfigVersion p_version, stream_reader* reader, abort_callback& p_abort)
{
    pfc::string8 temp;
    reader->read_string(temp, p_abort);
    m_path = temp;
    reader->read_lendian_t(m_mask_type, p_abort);
    if (m_mask_type == uie::MASK_BITMAP) {
        reader->read_string(temp, p_abort);
        m_mask_path = temp;
    } else if (m_mask_type == uie::MASK_COLOUR)
        reader->read_lendian_t(m_mask_colour, p_abort);
}

void CustomImage::read_from_file(const char* p_base, const char* p_name, FCBReader& reader, abort_callback& p_abort)
{
    while (reader.get_remaining() > 0) {
        const auto id = reader.read_item<CustomImageIdentifier>();
        const auto size = reader.read_item<uint32_t>();

        switch (id) {
        case I_CUSTOM_BUTTON_MASK_TYPE:
            m_mask_type = reader.read_item<decltype(m_mask_type)>();
            break;
        case I_CUSTOM_BUTTON_MASK_COLOUR:
            m_mask_colour = reader.read_item<COLORREF>();
            break;
        case I_CUSTOM_BUTTON_MASK_PATH:
        case I_CUSTOM_BUTTON_PATH: {
            const auto path = reader.read_bytes<char>(size);

            if (id == I_CUSTOM_BUTTON_MASK_PATH)
                m_mask_path.set_string(path.data(), path.size());
            else
                m_path.set_string(path.data(), path.size());
            break;
        }
        case I_CUSTOM_BUTTON_IMAGE_DATA: {
            MemoryFCBReader data_reader(reader.read_bytes(size), p_abort);
            std::vector<char> name;
            std::vector<uint8_t> data;
            while (data_reader.get_remaining() > 0) {
                const auto id_data = data_reader.read_item<ImageIdentifier>();
                const auto size_data = data_reader.read_item<uint32_t>();

                switch (id_data) {
                case IMAGE_NAME:
                    name = data_reader.read_bytes<char>(size_data);
                    validate_image_name({name.data(), name.size()});
                    break;
                case IMAGE_DATA:
                    data = data_reader.read_bytes(size_data);
                    break;
                default:
                    data_reader.skip(size_data);
                    break;
                }
            }
            {
                const auto images_root = std::format(R"({}\images)", p_base);
                const auto output_dir = std::format(R"({}\{})", images_root, p_name);
                if (!filesystem::g_exists(images_root.c_str(), p_abort))
                    filesystem::g_create_directory(images_root.c_str(), p_abort);
                if (!filesystem::g_exists(output_dir.c_str(), p_abort))
                    filesystem::g_create_directory(output_dir.c_str(), p_abort);

                service_ptr_t<file> p_image;

                auto wname = std::format(R"({}\{})", output_dir, std::string_view(name.data(), name.size()));

                const auto name_only = pfc::string_filename(wname.c_str());
                const auto ext = pfc::string_extension(wname.c_str());
                unsigned n = 0;

                bool b_write = true;
                {
                    bool b_continue = false;
                    do {
                        bool b_exists = filesystem::g_exists(wname.c_str(), p_abort);
                        if (b_exists) {
                            b_continue = true;
                            service_ptr_t<file> p_temp;
                            try {
                                filesystem::g_open(p_temp, wname.c_str(), filesystem::open_mode_read, p_abort);
                                {
                                    bool b_same = false;
                                    g_compare_file_with_bytes(p_temp, data, b_same, p_abort);
                                    if (b_same) {
                                        b_write = false;
                                        b_continue = false;
                                    }
                                }
                            } catch (pfc::exception&) {
                            }
                        } else
                            b_continue = false;

                        if (b_continue && n < 100)
                            wname = std::format(R"({}\{}_{:02}.{})", output_dir, name_only.get_ptr(), n, ext.get_ptr());
                        n++;

                    } while (b_continue && n < 100);
                }

                if (b_write) {
                    filesystem::g_open(p_image, wname.c_str(), filesystem::open_mode_write_new, p_abort);
                    p_image->write(data.data(), data.size(), p_abort);
                }
                m_path = wname.c_str();
            }
            break;
        }
        case I_CUSTOM_BUTTON_MASK_DATA: {
            MemoryFCBReader data_reader(reader.read_bytes(size), p_abort);
            std::vector<char> name;
            std::vector<uint8_t> data;
            while (data_reader.get_remaining() > 0) {
                const auto id_data = data_reader.read_item<ImageIdentifier>();
                const auto size_data = data_reader.read_item<uint32_t>();
                data_reader.ensure_remaining(size_data);

                switch (id_data) {
                case IMAGE_NAME:
                    name = data_reader.read_bytes<char>(size_data);
                    validate_image_name({name.data(), name.size()});
                    break;
                case IMAGE_DATA:
                    data = data_reader.read_bytes(size_data);
                    break;
                default:
                    data_reader.skip(size_data);
                    break;
                }
            }
            {
                const auto images_root = std::format(R"({}\images)", p_base);
                const auto output_dir = std::format(R"({}\{})", images_root, p_name);
                if (!filesystem::g_exists(images_root.c_str(), p_abort))
                    filesystem::g_create_directory(images_root.c_str(), p_abort);
                if (!filesystem::g_exists(output_dir.c_str(), p_abort))
                    filesystem::g_create_directory(output_dir.c_str(), p_abort);
                service_ptr_t<file> p_image;

                auto wname = std::format(R"({}\{})", output_dir, std::string_view(name.data(), name.size()));

                const auto name_only = pfc::string_filename(wname.c_str());
                const auto ext = pfc::string_extension(wname.c_str());
                unsigned n = 0;
                bool b_write = true;
                {
                    bool b_continue = false;
                    do {
                        bool b_exists = filesystem::g_exists(wname.c_str(), p_abort);
                        if (b_exists) {
                            b_continue = true;
                            service_ptr_t<file> p_temp;
                            try {
                                filesystem::g_open(p_temp, wname.c_str(), filesystem::open_mode_read, p_abort);
                                {
                                    bool b_same = false;
                                    g_compare_file_with_bytes(p_temp, data, b_same, p_abort);
                                    if (b_same) {
                                        b_write = false;
                                        b_continue = false;
                                    }
                                }
                            } catch (pfc::exception&) {
                            }
                        } else
                            b_continue = false;

                        if (b_continue && n < 100)
                            wname = std::format(R"({}\{}_{:02}.{})", output_dir, name_only.get_ptr(), n, ext.get_ptr());
                        n++;

                    } while (b_continue && n < 100);
                }

                if (b_write) {
                    filesystem::g_open(p_image, wname.c_str(), filesystem::open_mode_write_new, p_abort);
                    p_image->write(data.data(), data.size(), p_abort);
                }
                m_mask_path = wname.c_str();
            }
            break;
        }
        default:
            reader.skip(size);
            break;
        }
    }
}

void CustomImage::write_to_file(stream_writer& p_file, bool b_paths, abort_callback& p_abort)
{
    p_file.write_lendian_t(I_CUSTOM_BUTTON_MASK_TYPE, p_abort);
    p_file.write_lendian_t(mmh::sizeof_t<uint32_t>(m_mask_type), p_abort);
    p_file.write_lendian_t(m_mask_type, p_abort);

    if (b_paths) {
        p_file.write_lendian_t(I_CUSTOM_BUTTON_PATH, p_abort);
        p_file.write_lendian_t(gsl::narrow<uint32_t>(m_path.length()), p_abort);
        p_file.write(m_path.get_ptr(), m_path.length(), p_abort);
    } else {
        pfc::string8 full_path;
        try {
            p_file.write_lendian_t(I_CUSTOM_BUTTON_IMAGE_DATA, p_abort);

            pfc::string8 canonical_path;
            service_ptr_t<file> p_image;
            full_path = get_path();
            filesystem::g_get_canonical_path(full_path, canonical_path);
            filesystem::g_open(p_image, canonical_path, filesystem::open_mode_read, p_abort);

            const auto name = string_filename_ext(m_path);

            const auto imagesize = gsl::narrow<uint32_t>(p_image->get_size(p_abort));

            const auto size = gsl::narrow<uint32_t>(imagesize + name.length() + 4 * sizeof(uint32_t));
            p_file.write_lendian_t(size, p_abort);

            p_file.write_lendian_t(IMAGE_NAME, p_abort);
            p_file.write_lendian_t(gsl::narrow<uint32_t>(name.length()), p_abort);
            p_file.write(name.get_ptr(), name.length(), p_abort);

            p_file.write_lendian_t(IMAGE_DATA, p_abort);
            p_file.write_lendian_t((unsigned)imagesize, p_abort);
            pfc::array_t<uint8_t> temp;
            temp.set_size((unsigned)imagesize);
            p_image->read(temp.get_ptr(), temp.get_size(), p_abort);
            p_file.write(temp.get_ptr(), temp.get_size(), p_abort);
        } catch (const pfc::exception& err) {
            pfc::string_formatter formatter;
            throw pfc::exception(formatter << "Error reading file \"" << full_path << "\" : " << err.what());
        }
    }
    if (m_mask_type == uie::MASK_BITMAP) {
        if (b_paths) {
            p_file.write_lendian_t(I_CUSTOM_BUTTON_MASK_PATH, p_abort);
            p_file.write_lendian_t(gsl::narrow<uint32_t>(m_mask_path.length()), p_abort);
            p_file.write(m_mask_path.get_ptr(), m_mask_path.length(), p_abort);
        } else {
            try {
                p_file.write_lendian_t(I_CUSTOM_BUTTON_MASK_DATA, p_abort);

                service_ptr_t<file> p_image;
                filesystem::g_open(p_image, m_mask_path, filesystem::open_mode_read, p_abort);

                const auto name = string_filename_ext(m_mask_path);

                const auto imagesize = gsl::narrow<uint32_t>(p_image->get_size(p_abort));

                const auto size
                    = gsl::narrow<uint32_t>(imagesize + name.length() + sizeof(IMAGE_NAME) + sizeof(IMAGE_DATA));
                p_file.write_lendian_t(size, p_abort);

                p_file.write_lendian_t(IMAGE_NAME, p_abort);
                p_file.write_lendian_t(gsl::narrow<uint32_t>(name.length()), p_abort);
                p_file.write(name.get_ptr(), name.length(), p_abort);

                p_file.write_lendian_t(IMAGE_DATA, p_abort);
                p_file.write_lendian_t(imagesize, p_abort);
                pfc::array_t<uint8_t> temp;
                temp.set_size(imagesize);
                p_image->read(temp.get_ptr(), temp.get_size(), p_abort);
                p_file.write(temp.get_ptr(), temp.get_size(), p_abort);
            } catch (const pfc::exception& err) {
                pfc::string_formatter formatter;
                throw pfc::exception(formatter << "Error reading file \"" << m_mask_path << "\" : " << err.what());
            }
        }
    }

    if (m_mask_type == uie::MASK_COLOUR) {
        p_file.write_lendian_t(I_CUSTOM_BUTTON_MASK_COLOUR, p_abort);
        p_file.write_lendian_t(mmh::sizeof_t<uint32_t>(m_mask_colour), p_abort);
        p_file.write_lendian_t(m_mask_colour, p_abort);
    }
}

} // namespace cui::toolbars::buttons
