#pragma once
// Original test-only C++17 fixture directory helper. Avoid depending on
// compiler-specific visibility of POSIX mkdtemp in Apple SDK/libc++ headers.
#include <chrono>
#include <filesystem>
#include <random>
#include <stdexcept>
#include <string>
#include <system_error>
namespace csqa {
inline std::filesystem::path temporaryFixture(const char* prefix){
    namespace fs=std::filesystem;
    auto root=fs::temp_directory_path();std::random_device entropy;
    for(unsigned attempt=0;attempt<64;++attempt){
        const auto stamp=std::chrono::steady_clock::now().time_since_epoch().count();
        auto path=root/(std::string(prefix)+"-"+std::to_string(stamp)+"-"+std::to_string(entropy())+"-"+std::to_string(attempt));
        std::error_code ec;
        if(fs::create_directory(path,ec)){
            // All fixtures are generated synthetic data. Make the new directory
            // owner-only before populating it; never claim an existing path.
            fs::permissions(path,fs::perms::owner_all,fs::perm_options::replace,ec);
            if(ec){std::error_code ignored;fs::remove(path,ignored);throw std::system_error(ec,"fixture permissions");}
            // Resolvers intentionally publish canonical physical paths. Darwin
            // temp_directory_path() commonly starts with /var while canonical
            // paths start with /private/var; preserve exact equality tests.
            auto physical=fs::canonical(path,ec);
            if(ec){std::error_code ignored;fs::remove(path,ignored);throw std::system_error(ec,"fixture canonical directory");}
            return physical;
        }
        if(ec&&ec!=std::errc::file_exists)throw std::system_error(ec,"fixture directory");
    }
    throw std::runtime_error("could not reserve fresh synthetic fixture directory");
}
}
