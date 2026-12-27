#pragma once
#include <map>
#include <memory>
#include <string>
#include <vector>
namespace store {
struct CoverImage {
    int width=0, height=0;
    std::vector<unsigned char> rgba;
};
using ImagePtr=std::shared_ptr<const CoverImage>;
using ImageMap=std::map<std::string,ImagePtr>;
// Decode only PNG/JPEG, with bounded dimensions and output memory.
ImagePtr decode_image(const std::string& bytes,std::string& error);
}
