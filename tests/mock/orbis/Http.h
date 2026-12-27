// Linux test doubles only. Never linked into the PS4 executable.
#pragma once
#include <stdint.h>
#include <stddef.h>
struct SslPem {char* ptr;size_t size;};
enum {ORBIS_HTTP_VERSION_1_1,ORBIS_METHOD_GET};
int sceHttpCreateConnectionWithURL(...);
int sceHttpCreateRequestWithURL(...);
int sceHttpCreateTemplate(...);
int sceHttpDeleteConnection(...);
int sceHttpDeleteRequest(...);
int sceHttpDeleteTemplate(...);
int sceHttpGetAllResponseHeaders(int,char**,size_t*);
int sceHttpGetResponseContentLength(...);
int sceHttpGetStatusCode(int,int32_t*);
int sceHttpInit(...);
int sceHttpReadData(int,void*,uint32_t);
int sceHttpSendRequest(...);
int sceHttpSetConnectTimeOut(...);
int sceHttpSetResolveTimeOut(...);
int sceHttpSetSendTimeOut(...);
int sceHttpTerm(...);
int sceHttpsLoadCert(...);
int sceNetInit(...);
int sceNetPoolCreate(...);
int sceNetPoolDestroy(...);
int sceSslInit(...);
int sceSysmoduleLoadModuleInternal(...);
enum { ORBIS_SYSMODULE_INTERNAL_SSL, ORBIS_SYSMODULE_INTERNAL_HTTP };
