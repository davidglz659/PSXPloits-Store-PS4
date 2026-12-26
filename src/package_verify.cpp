#include "package_verify.hpp"
#include "sha256.hpp"

#include <fcntl.h>
#include <cerrno>
#ifdef ORBIS
#include <orbis/libkernel.h>
#endif
#include <cstdio>
#include <sstream>
#include <sys/stat.h>
#include <unistd.h>

namespace fpkgi {

bool verify_package_file(const char* path, uint64_t expected_size, const std::string& expected_sha256,
                         PackageVerification& result, std::string& error) {
    error.clear();
    result = PackageVerification();

    const int fd = open(path, O_RDONLY | O_NOFOLLOW);
    if (fd < 0) {
        error = "cannot securely open package file";
        return false;
    }
#ifdef ORBIS
    OrbisKernelStat info = {};
    const int stat_result=sceKernelFstat(fd,&info);
#else
    struct stat info = {};
    const int stat_result=fstat(fd,&info);
#endif
    if (stat_result != 0 || info.st_size < 0 || !S_ISREG(info.st_mode)) {
        close(fd);
        error = "package path is not a regular file";
        return false;
    }
    result.actual_size = static_cast<uint64_t>(info.st_size);
    if (result.actual_size != expected_size) {
        close(fd);
        std::ostringstream out;
        out << "package size mismatch: expected " << expected_size << ", got " << result.actual_size;
        error = out.str();
        return false;
    }

    unsigned char magic[4]={0,0,0,0};size_t read_count=0;
    while(read_count<sizeof(magic)){
        ssize_t n=read(fd,magic+read_count,sizeof(magic)-read_count);
        if(n<0&&errno==EINTR)continue;
        if(n<=0){close(fd);error="cannot read package magic";return false;}
        read_count+=static_cast<size_t>(n);
    }
    result.magic_valid=magic[0]==0x7f&&magic[1]==0x43&&magic[2]==0x4e&&magic[3]==0x54;
    if(!result.magic_valid){close(fd);error="package magic mismatch (expected 7F 43 4E 54)";return false;}
    if(!expected_sha256.empty()){
        if(lseek(fd,0,SEEK_SET)!=0||!sha256_fd(fd,expected_size,result.actual_sha256,error)){
            close(fd);if(error.empty())error="cannot rewind package for hashing";return false;
        }
        if(result.actual_sha256!=expected_sha256){close(fd);error="package SHA-256 mismatch";return false;}
    }
    if(close(fd)!=0){error="cannot close package file after verification";return false;}
    return true;
}

} // namespace fpkgi
