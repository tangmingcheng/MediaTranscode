#pragma once

#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>

namespace media::ffmpeg::graph {

class MediaCudaDriverLibrary final {
public:
    MediaCudaDriverLibrary() : handle_(LoadLibraryExW(L"nvcuda.dll", nullptr, LOAD_LIBRARY_SEARCH_SYSTEM32)) {}
    ~MediaCudaDriverLibrary() { if (handle_) FreeLibrary(handle_); }
    MediaCudaDriverLibrary(const MediaCudaDriverLibrary&) = delete;
    MediaCudaDriverLibrary& operator=(const MediaCudaDriverLibrary&) = delete;
    template<class T> T* symbol(const char* name) const
    { return handle_ ? reinterpret_cast<T*>(GetProcAddress(handle_, name)) : nullptr; }
private:
    HMODULE handle_;
};

} // namespace media::ffmpeg::graph
