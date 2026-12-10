#pragma once

#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>

namespace byteon {

class SingleInstance {
public:
    SingleInstance();
    ~SingleInstance();

    bool TryAcquire(const wchar_t* mutexName = L"Local\\ByteOnSystemMonitorSingleInstance");
    void NotifyExistingInstance() const;
    static UINT GetRaiseMessageId();

private:
    HANDLE mutex_ = nullptr;
    bool acquired_ = false;
};

} // namespace byteon
