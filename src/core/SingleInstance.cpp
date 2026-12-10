#include "SingleInstance.h"

namespace byteon {

SingleInstance::SingleInstance() = default;

SingleInstance::~SingleInstance() {
    if (mutex_) {
        if (acquired_) {
            ReleaseMutex(mutex_);
        }
        CloseHandle(mutex_);
        mutex_ = nullptr;
    }
}

bool SingleInstance::TryAcquire(const wchar_t* mutexName) {
    mutex_ = CreateMutexW(nullptr, TRUE, mutexName);
    if (!mutex_) return true;
    if (GetLastError() == ERROR_ALREADY_EXISTS) {
        acquired_ = false;
        return false;
    }
    acquired_ = true;
    return true;
}

UINT SingleInstance::GetRaiseMessageId() {
    static UINT msgId = RegisterWindowMessageW(L"ByteOn_RaiseDashboard_Msg");
    return msgId;
}

void SingleInstance::NotifyExistingInstance() const {
    PostMessageW(HWND_BROADCAST, GetRaiseMessageId(), 0, 0);
}

} // namespace byteon
