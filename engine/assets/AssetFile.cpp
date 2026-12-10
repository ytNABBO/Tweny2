#include "AssetFile.h"

#include <cerrno>
#include <chrono>
#include <system_error>
#include <utility>

namespace Tweny2 {
    namespace {
        std::FILE* createTemporaryFile(const std::filesystem::path& directory, std::filesystem::path& temporary) {
            constexpr int MAX_ATTEMPTS = 100;
            const auto timestamp = std::chrono::steady_clock::now().time_since_epoch().count();
            const auto prefix = ".tweny2-" + std::to_string(timestamp) + "-";
            for (int attempt = 0; attempt < MAX_ATTEMPTS; ++attempt) {
                temporary = directory / (prefix + std::to_string(attempt) + ".tmp");
                // Exclusive creation protects concurrent saves.
#ifdef _WIN32
                std::FILE* file = _wfopen(temporary.c_str(), L"wbx");
#else
                std::FILE* file = std::fopen(temporary.c_str(), "wbx");
#endif
                if (file || errno != EEXIST) {
                    return file;
                }
            }
            return nullptr;
        }

        class TemporaryFile {
        public:
            TemporaryFile(std::filesystem::path path, std::FILE* file) : path(std::move(path)), m_file(file) {}
            ~TemporaryFile() {
                if (m_file) {
                    close();
                }
                if (!path.empty()) {
                    std::error_code cleanupError;
                    std::filesystem::remove(path, cleanupError);
                }
            }

            TemporaryFile(const TemporaryFile&) = delete;
            TemporaryFile& operator=(const TemporaryFile&) = delete;

            bool close() { return std::fclose(std::exchange(m_file, nullptr)) == 0; }
            std::filesystem::path path;

        private:
            std::FILE* m_file;
        };
    }

    bool writeAssetFile(const std::filesystem::path& path, std::string& error, AssetSaveMode mode,
                        std::string_view kind, const std::function<bool(std::FILE*)>& write) {
        const auto& text = path.native();
        const std::string asset(kind);
        if (path.filename().empty() || text.find(std::filesystem::path::value_type{}) != text.npos) {
            error = "expected a " + asset + " filename without null bytes";
            return false;
        }

        std::filesystem::path temporaryPath;
        std::FILE* file = createTemporaryFile(path.parent_path(), temporaryPath);
        if (!file) {
            error = "could not create a temporary file next to '" + path.u8string() + "'";
            return false;
        }
        TemporaryFile temporary(std::move(temporaryPath), file);
        std::error_code fileError;
#ifndef _WIN32
        if (mode == AssetSaveMode::Replace) {
            const auto existing = std::filesystem::symlink_status(path, fileError);
            if (fileError == std::errc::no_such_file_or_directory) {
                fileError.clear();
            } else if (!fileError && std::filesystem::is_regular_file(existing)) {
                std::filesystem::permissions(temporary.path, existing.permissions() & std::filesystem::perms::all,
                                             fileError);
            }
        }
#endif
        const bool wroteData = !fileError && write(file);
        const bool closed = temporary.close();
        if (!wroteData || !closed) {
            error = fileError
                ? "could not preserve permissions for '" + path.u8string() + "': " + fileError.message()
                : "could not write " + asset + " data for '" + path.u8string() + "'";
            return false;
        }

        if (mode == AssetSaveMode::CreateNew) {
            // A hard link publishes the complete file without replacing an existing entry.
            std::filesystem::create_hard_link(temporary.path, path, fileError);
            if (fileError == std::errc::file_exists) {
                error = "the destination already exists at '" + path.u8string() + "'";
                return false;
            }
            if (fileError) {
                error = "could not create a new " + asset + " at '" + path.u8string()
                    + "' using a hard link: " + fileError.message();
                return false;
            }
        } else {
            std::filesystem::rename(temporary.path, path, fileError);
            if (fileError) {
                error = "could not replace '" + path.u8string() + "': " + fileError.message();
                return false;
            }
            temporary.path.clear();
        }

        error.clear();
        return true;
    }

    bool writeAssetText(std::FILE* file, std::string_view text) {
        return text.empty() || std::fwrite(text.data(), 1, text.size(), file) == text.size();
    }
}
