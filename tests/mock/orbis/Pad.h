#include <stdint.h>
struct OrbisPadData {uint32_t buttons;struct {uint8_t x,y;} leftStick;bool connected;};
extern "C" int32_t scePadReadState(int32_t,OrbisPadData*);
extern "C" int32_t scePadInit();
extern "C" int32_t scePadGetHandle(int32_t,uint32_t,uint32_t);
extern "C" int32_t scePadOpen(int32_t,int32_t,int32_t,void*);
