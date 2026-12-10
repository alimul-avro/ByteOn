#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#include <compressapi.h>

#include <cstdint>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <string>
#include <vector>

// Usage: ByteOnPacker.exe <source_dir> <output_payload_bin>
// Produces LZMS-compressed archive:
//   [uint32 magic 'B','O','P','K'][uint64 rawSize][uint64 compSize][compBytes...]
// Uncompressed stream format:
//   [uint32 fileCount] followed by { [uint32 pathLen][utf8 path][uint64 dataSize][dataBytes...] }

namespace {
void WriteU32(std::vector<uint8_t>& out, uint32_t v) {
    const uint8_t* p = reinterpret_cast<const uint8_t*>(&v);
    out.insert(out.end(), p, p + sizeof(v));
}
void WriteU64(std::vector<uint8_t>& out, uint64_t v) {
    const uint8_t* p = reinterpret_cast<const uint8_t*>(&v);
    out.insert(out.end(), p, p + sizeof(v));
}
std::string WideToUtf8(const std::wstring& w) {
    if (w.empty()) return {};
    int n = WideCharToMultiByte(CP_UTF8, 0, w.data(), static_cast<int>(w.size()), nullptr, 0, nullptr, nullptr);
    std::string out(static_cast<size_t>(n), '\0');
    WideCharToMultiByte(CP_UTF8, 0, w.data(), static_cast<int>(w.size()), out.data(), n, nullptr, nullptr);
    return out;
}
} // namespace

int wmain(int argc, wchar_t** argv) {
    if (argc < 3) {
        std::cerr << "Usage: ByteOnPacker <source_dir> <output_payload.bin>\n";
        return 1;
    }
    std::filesystem::path srcDir(argv[1]);
    std::filesystem::path outFile(argv[2]);

    struct FileBlob {
        std::string relPath;
        std::vector<uint8_t> bytes;
    };
    std::vector<FileBlob> files;

    std::error_code ec;
    for (const auto& entry : std::filesystem::recursive_directory_iterator(srcDir, ec)) {
        if (!entry.is_regular_file()) continue;
        auto rel = std::filesystem::relative(entry.path(), srcDir, ec);
        std::ifstream ifs(entry.path(), std::ios::binary);
        if (!ifs.is_open()) continue;
        std::vector<uint8_t> data((std::istreambuf_iterator<char>(ifs)), std::istreambuf_iterator<char>());
        files.push_back({WideToUtf8(rel.generic_wstring()), std::move(data)});
    }

    std::vector<uint8_t> raw;
    WriteU32(raw, static_cast<uint32_t>(files.size()));
    for (const auto& f : files) {
        WriteU32(raw, static_cast<uint32_t>(f.relPath.size()));
        raw.insert(raw.end(), f.relPath.begin(), f.relPath.end());
        WriteU64(raw, static_cast<uint64_t>(f.bytes.size()));
        raw.insert(raw.end(), f.bytes.begin(), f.bytes.end());
    }

    COMPRESSOR_HANDLE comp = nullptr;
    if (!CreateCompressor(COMPRESS_ALGORITHM_LZMS, nullptr, &comp)) {
        std::cerr << "CreateCompressor failed: " << GetLastError() << "\n";
        return 2;
    }

    SIZE_T compSize = 0;
    Compress(comp, raw.data(), raw.size(), nullptr, 0, &compSize);
    std::vector<uint8_t> compressed(compSize);
    if (!Compress(comp, raw.data(), raw.size(), compressed.data(), compressed.size(), &compSize)) {
        std::cerr << "Compress failed: " << GetLastError() << "\n";
        CloseCompressor(comp);
        return 3;
    }
    compressed.resize(compSize);
    CloseCompressor(comp);

    std::filesystem::create_directories(outFile.parent_path(), ec);
    std::ofstream ofs(outFile, std::ios::binary | std::ios::trunc);
    if (!ofs.is_open()) return 4;

    const char magic[4] = {'B', 'O', 'P', 'K'};
    uint64_t rawSz = raw.size();
    uint64_t cmpSz = compressed.size();
    ofs.write(magic, 4);
    ofs.write(reinterpret_cast<const char*>(&rawSz), sizeof(rawSz));
    ofs.write(reinterpret_cast<const char*>(&cmpSz), sizeof(cmpSz));
    ofs.write(reinterpret_cast<const char*>(compressed.data()), static_cast<std::streamsize>(compressed.size()));
    std::cout << "Packed " << files.size() << " files (" << rawSz << " -> " << cmpSz << " bytes LZMS)\n";
    return 0;
}
