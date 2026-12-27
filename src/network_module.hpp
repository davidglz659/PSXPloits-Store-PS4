#pragma once
#include <orbis/Sysmodule.h>
#include <cstdint>

namespace fpkgi {
// Load NET once before display setup. HttpClient may retry a failed load.
// The startup call precedes the single network worker.
inline int32_t load_network_module(){
    static bool ready=false;
    if(ready)return 0;
    const auto rc=static_cast<int32_t>(sceSysmoduleLoadModuleInternal(ORBIS_SYSMODULE_INTERNAL_NET));
    ready=rc==0;
    return rc;
}
}
