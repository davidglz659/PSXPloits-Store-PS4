#pragma once
#include <stdint.h>
typedef uint8_t Uint8;
typedef uint16_t Uint16;
typedef uint32_t Uint32;
typedef struct SDL_Renderer SDL_Renderer;
typedef struct SDL_Texture SDL_Texture;
typedef struct SDL_RWops SDL_RWops;
typedef struct SDL_Palette SDL_Palette;
typedef struct SDL_Rect {int x,y,w,h;} SDL_Rect;
typedef struct SDL_Color {Uint8 r,g,b,a;} SDL_Color;
typedef struct SDL_PixelFormat {Uint32 format;SDL_Palette* palette;Uint8 BitsPerPixel,BytesPerPixel,padding[2];Uint32 Rmask,Gmask,Bmask,Amask;Uint8 Rloss,Gloss,Bloss,Aloss,Rshift,Gshift,Bshift,Ashift;int refcount;struct SDL_PixelFormat* next;} SDL_PixelFormat;
typedef struct SDL_Surface {Uint32 flags;SDL_PixelFormat* format;int w,h,pitch;void* pixels;void* userdata;int locked;void* list_blitmap;SDL_Rect clip_rect;void* map;int refcount;} SDL_Surface;
enum SDL_BlendMode {SDL_BLENDMODE_NONE=0,SDL_BLENDMODE_BLEND=1};
extern "C" {
int SDL_Init(Uint32);
int SDL_SetHint(const char*,const char*);
void SDL_Quit(void);
const char* SDL_GetError(void);
SDL_RWops* SDL_RWFromFile(const char*,const char*);
SDL_Surface* SDL_LoadBMP_RW(SDL_RWops*,int);
int SDL_SaveBMP_RW(SDL_Surface*,SDL_RWops*,int);
SDL_Surface* SDL_CreateRGBSurface(Uint32,int,int,int,Uint32,Uint32,Uint32,Uint32);
SDL_Surface* SDL_CreateRGBSurfaceFrom(void*,int,int,int,int,Uint32,Uint32,Uint32,Uint32);
void SDL_FreeSurface(SDL_Surface*);
int SDL_LockSurface(SDL_Surface*);
void SDL_UnlockSurface(SDL_Surface*);
SDL_Renderer* SDL_CreateSoftwareRenderer(SDL_Surface*);
void SDL_DestroyRenderer(SDL_Renderer*);
SDL_Texture* SDL_CreateTextureFromSurface(SDL_Renderer*,SDL_Surface*);
void SDL_DestroyTexture(SDL_Texture*);
int SDL_SetTextureBlendMode(SDL_Texture*,SDL_BlendMode);
int SDL_SetTextureColorMod(SDL_Texture*,Uint8,Uint8,Uint8);
int SDL_QueryTexture(SDL_Texture*,Uint32*,int*,int*,int*);
int SDL_SetRenderDrawColor(SDL_Renderer*,Uint8,Uint8,Uint8,Uint8);
int SDL_RenderFillRect(SDL_Renderer*,const SDL_Rect*);
int SDL_RenderDrawLine(SDL_Renderer*,int,int,int,int);
int SDL_RenderCopy(SDL_Renderer*,SDL_Texture*,const SDL_Rect*,const SDL_Rect*);
void SDL_RenderPresent(SDL_Renderer*);
}
#define SDL_LoadBMP(file) SDL_LoadBMP_RW(SDL_RWFromFile(file,"rb"),1)
#define SDL_SaveBMP(surface,file) SDL_SaveBMP_RW(surface,SDL_RWFromFile(file,"wb"),1)
struct SDL_Window; struct SDL_Joystick;
struct SDL_DisplayMode { Uint32 format; int w,h,refresh_rate; void* driverdata; };
extern "C" int SDL_GetCurrentDisplayMode(int,SDL_DisplayMode*);
extern "C" int SDL_GetDesktopDisplayMode(int,SDL_DisplayMode*);
extern "C" void SDL_GetWindowPosition(SDL_Window*,int*,int*);
extern "C" int SDL_RenderSetLogicalSize(SDL_Renderer*,int,int);
enum {SDL_INIT_VIDEO=1,SDL_INIT_JOYSTICK=2,SDL_WINDOWPOS_UNDEFINED=0x1FFF0000,SDL_QUIT=1,SDL_KEYDOWN=2,SDL_JOYHATMOTION=3,SDL_JOYBUTTONDOWN=4,SDL_HAT_UP=1,SDL_HAT_DOWN=2,SDL_HAT_LEFT=4,SDL_HAT_RIGHT=8,SDLK_UP=30,SDLK_DOWN,SDLK_LEFT,SDLK_RIGHT,SDLK_RETURN,SDLK_ESCAPE,SDLK_q,SDLK_e,SDLK_s,SDLK_r};
struct SDL_Event{int type;struct{struct{int sym;} keysym;}key;struct{int value;}jhat;struct{int button;}jbutton;};
extern "C" {
Uint32 SDL_GetTicks();
SDL_Window* SDL_CreateWindow(const char*,int,int,int,int,Uint32);
SDL_Surface* SDL_GetWindowSurface(SDL_Window*);
void SDL_DestroyWindow(SDL_Window*);
int SDL_NumJoysticks();
SDL_Joystick* SDL_JoystickOpen(int);
void SDL_JoystickClose(SDL_Joystick*);
int SDL_UpdateWindowSurface(SDL_Window*);
void SDL_Delay(Uint32);
int SDL_PollEvent(SDL_Event*);
}
extern "C" int16_t SDL_JoystickGetAxis(SDL_Joystick*,int);
extern "C" Uint8 SDL_JoystickGetButton(SDL_Joystick*,int);
extern "C" Uint8 SDL_JoystickGetHat(SDL_Joystick*,int);
extern "C" int SDL_InitSubSystem(Uint32);
