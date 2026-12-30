// Windows: the last picture of a window as a JPEG file, which is a twentieth of its size. Only the model that the person chose
// in their ChatGPT account gets it, and only when it asks where something is.
#define WIN32_LEAN_AND_MEAN
#define COBJMACROS
#include <windows.h>
#include <ole2.h>
#include <wincodec.h>
#include <stdbool.h>
#include <stdlib.h>
#include <string.h>
#include "control.h"

static const GUID WIC = { 0xcacaf262, 0x9370, 0x4615, { 0xa1, 0x3b, 0x9f, 0x55, 0x39, 0xda, 0x4c, 0x0a } };        // CLSID_WICImagingFactory
static const GUID IS_FACTORY = { 0xec5ec8a9, 0xc395, 0x4314, { 0x9c, 0x77, 0x54, 0xd7, 0xa9, 0x35, 0xff, 0x70 } }; // IID_IWICImagingFactory
static const GUID JPEG = { 0x19e4a5aa, 0x5662, 0x4fc5, { 0xa0, 0xc0, 0x17, 0x58, 0x02, 0x8e, 0x10, 0x57 } };       // GUID_ContainerFormatJpeg
static const GUID BLUE_GREEN_RED = { 0x6fddc324, 0x4e03, 0x4bfe, { 0xb1, 0x85, 0x3d, 0x77, 0x76, 0x8d, 0xc9, 0x0c } }; // GUID_WICPixelFormat24bppBGR

// Writes the picture into the stream. Its lines go from the lowest to the top one, and a JPEG's the other way.
static bool write_jpeg(IWICImagingFactory *f, IStream *to, const BITMAPINFOHEADER *head, uint8_t *pixels) {
    IWICBitmapEncoder *encoder = NULL;
    IWICBitmapFrameEncode *frame = NULL;
    IPropertyBag2 *options = NULL;
    WICPixelFormatGUID format = BLUE_GREEN_RED;
    UINT line = (UINT)((head->biWidth * 3 + 3) & ~3);
    wchar_t name[] = L"ImageQuality";
    PROPBAG2 quality = { .pstrName = name };
    VARIANT much = { .vt = VT_R4, .fltVal = 0.8f };
    bool ok = SUCCEEDED(IWICImagingFactory_CreateEncoder(f, &JPEG, NULL, &encoder)) && SUCCEEDED(IWICBitmapEncoder_Initialize(encoder, to, WICBitmapEncoderNoCache))
        && SUCCEEDED(IWICBitmapEncoder_CreateNewFrame(encoder, &frame, &options)) && SUCCEEDED(IPropertyBag2_Write(options, 1, &quality, &much))
        && SUCCEEDED(IWICBitmapFrameEncode_Initialize(frame, options)) && SUCCEEDED(IWICBitmapFrameEncode_SetSize(frame, (UINT)head->biWidth, (UINT)head->biHeight))
        && SUCCEEDED(IWICBitmapFrameEncode_SetPixelFormat(frame, &format)) && !memcmp(&format, &BLUE_GREEN_RED, sizeof format);
    for (LONG y = head->biHeight; ok && y--;) ok = SUCCEEDED(IWICBitmapFrameEncode_WritePixels(frame, 1, line, line, pixels + (size_t)y * line));
    ok = ok && SUCCEEDED(IWICBitmapFrameEncode_Commit(frame)) && SUCCEEDED(IWICBitmapEncoder_Commit(encoder));
    if (options) IPropertyBag2_Release(options);
    if (frame) IWICBitmapFrameEncode_Release(frame);
    if (encoder) IWICBitmapEncoder_Release(encoder);
    return ok;
}

uint8_t *ctl_picture_small(size_t *size) {
    size_t whole = 0;
    uint8_t *file = ctl_picture(&whole), *out = NULL;
    *size = 0;
    if (!file) return NULL;
    BITMAPINFOHEADER head;
    memcpy(&head, file + sizeof(BITMAPFILEHEADER), sizeof head);
    HRESULT up = CoInitializeEx(NULL, COINIT_MULTITHREADED);
    IWICImagingFactory *f = NULL;
    IStream *to = NULL;
    HGLOBAL memory = NULL;
    STATSTG about = { 0 };
    if (SUCCEEDED(CoCreateInstance(&WIC, NULL, CLSCTX_INPROC_SERVER, &IS_FACTORY, (void **)&f)) && SUCCEEDED(CreateStreamOnHGlobal(NULL, TRUE, &to))
        && write_jpeg(f, to, &head, file + sizeof(BITMAPFILEHEADER) + sizeof head) && SUCCEEDED(IStream_Stat(to, &about, STATFLAG_NONAME)) && SUCCEEDED(GetHGlobalFromStream(to, &memory))) {
        void *from = GlobalLock(memory);
        out = from ? malloc((size_t)about.cbSize.QuadPart) : NULL;
        if (out) { *size = (size_t)about.cbSize.QuadPart; memcpy(out, from, *size); }
        if (from) GlobalUnlock(memory);
    }
    if (to) IStream_Release(to);
    if (f) IWICImagingFactory_Release(f);
    if (SUCCEEDED(up)) CoUninitialize();
    free(file);
    return out;
}

uint32_t ctl_picture_size(void) {
    size_t whole = 0;
    uint8_t *file = ctl_picture(&whole);
    if (!file) return 0;
    BITMAPINFOHEADER head;
    memcpy(&head, file + sizeof(BITMAPFILEHEADER), sizeof head);
    free(file);
    return (uint32_t)head.biWidth << 16 | (uint32_t)head.biHeight;
}
