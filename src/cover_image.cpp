#include "cover_image.hpp"
#include "store_runtime.hpp"
#include <algorithm>
#include <cstring>
#include <memory>
#define STBI_ONLY_PNG
#define STBI_ONLY_JPEG
#define STBI_NO_STDIO
#define STBI_NO_THREAD_LOCALS
#define STBI_NO_SIMD
#define STBI_MAX_DIMENSIONS 2048
#define STB_IMAGE_IMPLEMENTATION
#include "stb_image.h"
namespace store {
ImagePtr decode_image(const std::string& bytes,std::string& error) {
    error.clear();
    if(!valid_cover(bytes)){error="invalid PNG/JPEG signature or size";return {};}
    const auto* data=reinterpret_cast<const unsigned char*>(bytes.data());
    int w=0,h=0,n=0;
    if(!stbi_info_from_memory(data,static_cast<int>(bytes.size()),&w,&h,&n)
        || w<=0||h<=0||w>2048||h>2048){error="invalid image dimensions or header";return {};}
    std::unique_ptr<unsigned char,decltype(&stbi_image_free)> pixels(
        stbi_load_from_memory(data,static_cast<int>(bytes.size()),&w,&h,&n,4),stbi_image_free);
    if(!pixels){const char* reason=stbi_failure_reason();error=reason?reason:"image decode failed";return {};}
    if(w<=0||h<=0||w>2048||h>2048){error="invalid decoded dimensions";return {};}
    auto image=std::make_shared<CoverImage>();
    const double ratio=std::min(1.0,std::min(640.0/w,640.0/h));
    image->width=std::max(1,int(w*ratio));image->height=std::max(1,int(h*ratio));
    image->rgba.resize(size_t(image->width)*image->height*4);
    for(int y=0;y<image->height;++y)for(int x=0;x<image->width;++x){
        const size_t src=(size_t(y*h/image->height)*w+x*w/image->width)*4;
        const size_t dst=(size_t(y)*image->width+x)*4;
        std::memcpy(image->rgba.data()+dst,pixels.get()+src,4);
    }
    return image;
}
}
