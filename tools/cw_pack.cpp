#include <iostream>
#include <filesystem>
#include "PakVfs.hpp"

int main(int argc, char* argv[]) {
    if (argc < 3) {
        std::cerr << "Usage: cw_pack <data_directory> <output_pak_file>\n";
        return 1;
    }

    std::filesystem::path src = argv[1];
    std::filesystem::path dst = argv[2];

    std::cout << "Packing " << src.string() << " -> " << dst.string() << "...\n";
    if (!cw::vfs::packDirectory(src, dst)) {
        std::cerr << "Error: failed to pack directory!\n";
        return 1;
    }

    // Verify by opening and counting files
    cw::vfs::PakReader reader;
    if (!reader.open(dst)) {
        std::cerr << "Error: failed to verify created pak file!\n";
        return 1;
    }

    std::cout << "Success! Packed " << reader.fileCount() << " files into encrypted " << dst.string() << "\n";
    return 0;
}
