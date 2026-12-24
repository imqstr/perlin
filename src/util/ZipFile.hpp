#pragma once
#include "util/FileIo.hpp"

#include <miniz.h>

#include <cstdio>
#include <filesystem>
#include <string>

namespace perlin {
    inline bool OpenZipReader(mz_zip_archive& zip, const std::filesystem::path& path, FILE*& file,
                              mz_uint flags = 0) {
        file = file::OpenToRead(path);
        if (file) {
            zip = {};
            if (mz_zip_reader_init_cfile(&zip, file, 0, flags))
                return true;
            std::fclose(file);
            file = nullptr;
        }
        zip = {};
        return mz_zip_reader_init_file(&zip, path.string().c_str(), flags) != 0;
    }

    // The name of a file as mz_zip_reader_file_stat gives it, without the cost of its date.
    // Only an archive with 64 bit sizes opens although an entry has no valid header.
    inline bool ZipFileName(mz_zip_archive& zip, mz_uint index, std::string& name) {
        mz_zip_archive_file_stat stat;
        if (mz_zip_is_zip64(&zip) && !mz_zip_reader_file_stat(&zip, index, &stat))
            return false;
        char text[MZ_ZIP_MAX_ARCHIVE_FILENAME_SIZE];
        if (!mz_zip_reader_get_filename(&zip, index, text, sizeof(text)))
            return false;
        name = text;
        return true;
    }
}
