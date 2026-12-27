#include "file_length.hpp"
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
    if (stat_result != 0 || !S_ISREG(info.st_mode)) {
        close(fd);
        error = "package path is not a regular file";
        return false;
    }
    if (!file_length(fd, result.actual_size)) {
        close(fd);
        error = "cannot measure package length";
        return false;
    }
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

bool read_package_content_id(const char* path, const std::string& expected_title_id,
                             std::string& content_id, std::string& error, uint64_t base_size) {
    content_id.clear();error.clear();
    const int fd=open(path,O_RDONLY|O_NOFOLLOW);
    if(fd<0){error="cannot open PKG header";return false;}
    uint64_t actual=0;
    if(base_size&&(!file_length(fd,actual)||actual!=base_size||actual<4096)){
        close(fd);error="invalid base PKG length";return false;
    }
    unsigned char header[0x438]={};size_t done=0;
    const size_t required=base_size?sizeof(header):0x64;
    while(done<required){
        const ssize_t n=read(fd,header+done,required-done);
        if(n<0&&errno==EINTR)continue;
        if(n<=0)break;
        done+=static_cast<size_t>(n);
    }
    close(fd);
    if(done!=required||header[0]!=0x7f||header[1]!=0x43||header[2]!=0x4e||header[3]!=0x54){
        error="invalid or incomplete PKG header";return false;
    }
    const std::string id(reinterpret_cast<const char*>(header+0x40),36);
    if(id[6]!='-'||id[16]!='_'||id[19]!='-'||id.substr(7,9)!=expected_title_id){
        error="PKG content ID does not match expected title ID";return false;
    }
    for(size_t i=0;i<id.size();++i){
        if(i==6||i==16||i==19)continue;
        const char c=id[i];
        if(!((c>='A'&&c<='Z')||(c>='0'&&c<='9')||(c>='a'&&c<='z'))){
            error="invalid PKG content ID";return false;
        }
    }
    if(base_size){
        const auto be=[&](size_t pos,size_t length){
            uint64_t value=0;
            for(size_t i=0;i<length;++i)value=(value<<8)|header[pos+i];
            return value;
        };
        const uint64_t offset=be(0x20,8),body=be(0x28,8);
        if(be(0x430,8)!=base_size||offset>base_size||body>base_size-offset){
            error="inconsistent package body or declared size";return false;
        }
        if(be(0x74,4)!=0x1au||(be(0x78,4)&0x61100000u)){
            error="expected base application (PS4GD)";return false;
        }
    }
    content_id=id;return true;
}

} // namespace fpkgi
