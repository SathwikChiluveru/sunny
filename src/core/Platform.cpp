// melonDS::Platform implementation for Sunny.
// Modelled on melonDS/src/frontend/qt_sdl/Platform.cpp, minus EmuInstance/Config.
#include <cstdarg>
#include <cstdio>
#include <cstring>
#include <chrono>
#include <condition_variable>
#include <mutex>
#include <string>
#include <thread>

#include <QDebug>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QString>
#include <QtGlobal>

#include <SDL.h>

#include "Platform.h"
#include "SPI_Firmware.h"

#include "app/Settings.h"
#include "core/EmuCallbacks.h"

#ifdef _WIN32
#include <io.h>
#define SUNNY_FSEEK _fseeki64
#define SUNNY_FTELL _ftelli64
#else
#define SUNNY_FSEEK fseeko
#define SUNNY_FTELL ftello
#endif

namespace melonDS::Platform {

namespace {

Sunny::EmuCallbacks* cb(void* userdata)
{
    return static_cast<Sunny::EmuCallbacks*>(userdata);
}

FILE* toFile(FileHandle* f) { return reinterpret_cast<FILE*>(f); }

bool hostFileExists(const std::string& path)
{
    return QFileInfo(QString::fromStdString(path)).isFile();
}

constexpr char AccessMode(FileMode mode, bool fileExists)
{
    if (mode & FileMode::Append)
        return 'a';
    if (!(mode & FileMode::Write))
        return 'r';
    if (mode & FileMode::NoCreate)
        return 'r'; // "r+" (must exist)
    if ((mode & FileMode::Preserve) && fileExists)
        return 'r'; // "r+" (keep contents)
    return 'w';
}

std::string GetModeString(FileMode mode, bool fileExists)
{
    std::string s;
    const char access = AccessMode(mode, fileExists);
    s += access;
    // "+" when both reading and writing, or when writing through an "r" open.
    if ((mode & FileMode::ReadWrite) == FileMode::ReadWrite || (access == 'r' && (mode & FileMode::Write)))
        s += '+';
    if (!(mode & FileMode::Text))
        s += 'b';
    return s;
}

FILE* openHostFile(const std::string& path, const std::string& modeStr)
{
#ifdef _WIN32
    const std::wstring wpath = QString::fromStdString(path).toStdWString();
    const std::wstring wmode = QString::fromStdString(modeStr).toStdWString();
    return _wfopen(wpath.c_str(), wmode.c_str());
#else
    return fopen(QFile::encodeName(QString::fromStdString(path)).constData(), modeStr.c_str());
#endif
}

std::chrono::steady_clock::time_point startTime()
{
    static const auto t = std::chrono::steady_clock::now();
    return t;
}

// Ensure the epoch is fixed at static-init time.
const auto kStartInit = startTime();

} // namespace

// ---------------------------------------------------------------- stop

void SignalStop(StopReason reason, void* userdata)
{
    if (!userdata) return;
    Sunny::EmuStopReason r = Sunny::EmuStopReason::Unknown;
    switch (reason) {
    case StopReason::External: r = Sunny::EmuStopReason::External; break;
    case StopReason::GBAModeNotSupported: r = Sunny::EmuStopReason::GBAModeNotSupported; break;
    case StopReason::BadExceptionRegion: r = Sunny::EmuStopReason::BadExceptionRegion; break;
    case StopReason::PowerOff: r = Sunny::EmuStopReason::PowerOff; break;
    default: break;
    }
    cb(userdata)->onStop(r);
}

// ---------------------------------------------------------------- files

std::string GetLocalFilePath(const std::string& filename)
{
    const QString qpath = QString::fromStdString(filename);
    if (QDir::isAbsolutePath(qpath))
        return filename;
    return (Sunny::Settings::userDir() + QLatin1Char('/') + qpath).toStdString();
}

FileHandle* OpenFile(const std::string& path, FileMode mode)
{
    if ((mode & (FileMode::ReadWrite | FileMode::Append)) == FileMode::None) {
        Log(LogLevel::Error, "Attempted to open \"%s\" in neither read nor write mode (FileMode 0x%x)\n",
            path.c_str(), mode);
        return nullptr;
    }

    const bool exists = hostFileExists(path);
    if ((mode & FileMode::NoCreate) && !exists)
        return nullptr;

    const std::string modeStr = GetModeString(mode, exists);
    FILE* f = openHostFile(path, modeStr);
    if (!f) {
        Log(LogLevel::Debug, "Failed to open \"%s\" with FileMode 0x%x (\"%s\")\n",
            path.c_str(), mode, modeStr.c_str());
        return nullptr;
    }
    return reinterpret_cast<FileHandle*>(f);
}

FileHandle* OpenLocalFile(const std::string& path, FileMode mode)
{
    return OpenFile(GetLocalFilePath(path), mode);
}

bool FileExists(const std::string& name)
{
    return hostFileExists(name);
}

bool LocalFileExists(const std::string& name)
{
    return hostFileExists(GetLocalFilePath(name));
}

bool CheckFileWritable(const std::string& filepath)
{
    if (hostFileExists(filepath)) {
        FileHandle* f = OpenFile(filepath, FileMode::Append);
        if (!f) return false;
        CloseFile(f);
        return true;
    }
    // Don't leave an empty file behind: create and remove it.
    FileHandle* f = OpenFile(filepath, FileMode::Write);
    if (!f) return false;
    CloseFile(f);
    QFile::remove(QString::fromStdString(filepath));
    return true;
}

bool CheckLocalFileWritable(const std::string& filepath)
{
    return CheckFileWritable(GetLocalFilePath(filepath));
}

bool CloseFile(FileHandle* file)
{
    if (!file) return false;
    return fclose(toFile(file)) == 0;
}

bool IsEndOfFile(FileHandle* file)
{
    return feof(toFile(file)) != 0;
}

bool FileReadLine(char* str, int count, FileHandle* file)
{
    return fgets(str, count, toFile(file)) != nullptr;
}

u64 FilePosition(FileHandle* file)
{
    return static_cast<u64>(SUNNY_FTELL(toFile(file)));
}

bool FileSeek(FileHandle* file, s64 offset, FileSeekOrigin origin)
{
    int o = SEEK_SET;
    switch (origin) {
    case FileSeekOrigin::Start: o = SEEK_SET; break;
    case FileSeekOrigin::Current: o = SEEK_CUR; break;
    case FileSeekOrigin::End: o = SEEK_END; break;
    }
    return SUNNY_FSEEK(toFile(file), offset, o) == 0;
}

void FileRewind(FileHandle* file)
{
    rewind(toFile(file));
}

u64 FileRead(void* data, u64 size, u64 count, FileHandle* file)
{
    return fread(data, size, count, toFile(file));
}

bool FileFlush(FileHandle* file)
{
    return fflush(toFile(file)) == 0;
}

u64 FileWrite(const void* data, u64 size, u64 count, FileHandle* file)
{
    return fwrite(data, size, count, toFile(file));
}

u64 FileWriteFormatted(FileHandle* file, const char* fmt, ...)
{
    if (!fmt) return 0;
    va_list args;
    va_start(args, fmt);
    const int ret = vfprintf(toFile(file), fmt, args);
    va_end(args);
    return ret < 0 ? 0 : static_cast<u64>(ret);
}

u64 FileLength(FileHandle* file)
{
    FILE* f = toFile(file);
    const auto pos = SUNNY_FTELL(f);
    SUNNY_FSEEK(f, 0, SEEK_END);
    const auto len = SUNNY_FTELL(f);
    SUNNY_FSEEK(f, pos, SEEK_SET);
    return len < 0 ? 0 : static_cast<u64>(len);
}

// ---------------------------------------------------------------- log

void Log(LogLevel level, const char* fmt, ...)
{
    if (!fmt) return;
#ifdef QT_NO_DEBUG
    if (level == LogLevel::Debug || level == LogLevel::Info)
        return;
#endif
    char buf[2048];
    va_list args;
    va_start(args, fmt);
    vsnprintf(buf, sizeof(buf), fmt, args);
    va_end(args);

    size_t n = strlen(buf);
    while (n > 0 && (buf[n - 1] == '\n' || buf[n - 1] == '\r'))
        buf[--n] = '\0';
    if (n == 0) return;

    switch (level) {
    case LogLevel::Debug:
    case LogLevel::Info:
        qDebug().noquote() << "[melonDS]" << buf;
        break;
    case LogLevel::Warn:
    case LogLevel::Error:
        qWarning().noquote() << "[melonDS]" << buf;
        break;
    }
}

// ---------------------------------------------------------------- threads

struct Thread {
    std::thread t;
};

Thread* Thread_Create(std::function<void()> func)
{
    auto* th = new Thread;
    th->t = std::thread(std::move(func));
    return th;
}

void Thread_Free(Thread* thread)
{
    if (!thread) return;
    // melonDS always calls Thread_Wait first; join here just in case.
    if (thread->t.joinable())
        thread->t.join();
    delete thread;
}

void Thread_Wait(Thread* thread)
{
    if (thread && thread->t.joinable())
        thread->t.join();
}

struct Semaphore {
    std::mutex m;
    std::condition_variable cv;
    int count = 0;
};

Semaphore* Semaphore_Create()
{
    return new Semaphore;
}

void Semaphore_Free(Semaphore* sema)
{
    delete sema;
}

void Semaphore_Reset(Semaphore* sema)
{
    std::lock_guard<std::mutex> lock(sema->m);
    sema->count = 0;
}

void Semaphore_Wait(Semaphore* sema)
{
    std::unique_lock<std::mutex> lock(sema->m);
    sema->cv.wait(lock, [sema] { return sema->count > 0; });
    --sema->count;
}

bool Semaphore_TryWait(Semaphore* sema, int timeout_ms)
{
    std::unique_lock<std::mutex> lock(sema->m);
    if (timeout_ms <= 0) {
        if (sema->count <= 0) return false;
        --sema->count;
        return true;
    }
    if (!sema->cv.wait_for(lock, std::chrono::milliseconds(timeout_ms),
                           [sema] { return sema->count > 0; }))
        return false;
    --sema->count;
    return true;
}

void Semaphore_Post(Semaphore* sema, int count)
{
    {
        std::lock_guard<std::mutex> lock(sema->m);
        sema->count += count;
    }
    if (count == 1) sema->cv.notify_one();
    else sema->cv.notify_all();
}

struct Mutex {
    std::mutex m;
};

Mutex* Mutex_Create()
{
    return new Mutex;
}

void Mutex_Free(Mutex* mutex)
{
    delete mutex;
}

void Mutex_Lock(Mutex* mutex)
{
    mutex->m.lock();
}

void Mutex_Unlock(Mutex* mutex)
{
    mutex->m.unlock();
}

bool Mutex_TryLock(Mutex* mutex)
{
    return mutex->m.try_lock();
}

// ---------------------------------------------------------------- time

void Sleep(u64 usecs)
{
    std::this_thread::sleep_for(std::chrono::microseconds(usecs));
}

u64 GetMSCount()
{
    using namespace std::chrono;
    return static_cast<u64>(duration_cast<milliseconds>(steady_clock::now() - startTime()).count());
}

u64 GetUSCount()
{
    using namespace std::chrono;
    return static_cast<u64>(duration_cast<microseconds>(steady_clock::now() - startTime()).count());
}

// ---------------------------------------------------------------- saves

void WriteNDSSave(const u8* savedata, u32 savelen, u32 writeoffset, u32 writelen, void* userdata)
{
    if (userdata)
        cb(userdata)->onNDSSaveWrite(savedata, savelen, writeoffset, writelen);
}

void WriteGBASave(const u8* savedata, u32 savelen, u32 writeoffset, u32 writelen, void* userdata)
{
    if (userdata)
        cb(userdata)->onGBASaveWrite(savedata, savelen, writeoffset, writelen);
}

void WriteFirmware(const Firmware& /*firmware*/, u32 /*writeoffset*/, u32 /*writelen*/, void* /*userdata*/)
{
    // Generated firmware is rebuilt each boot; Wi-Fi settings aren't persisted in v1.
}

void WriteDateTime(int year, int month, int day, int hour, int minute, int second, void* userdata)
{
    if (userdata)
        cb(userdata)->onDateTimeWrite(year, month, day, hour, minute, second);
}

// ---------------------------------------------------------------- multiplayer (unsupported)

void MP_Begin(void*) {}
void MP_End(void*) {}
int MP_SendPacket(u8*, int len, u64, void*) { return len; }
int MP_RecvPacket(u8*, u64*, void*) { return 0; }
int MP_SendCmd(u8*, int len, u64, void*) { return len; }
int MP_SendReply(u8*, int len, u64, u16, void*) { return len; }
int MP_SendAck(u8*, int len, u64, void*) { return len; }
int MP_RecvHostPacket(u8*, u64*, void*) { return 0; }
u16 MP_RecvReplies(u8*, u64, u16, void*) { return 0; }

// ---------------------------------------------------------------- network (unsupported)

int Net_SendPacket(u8*, int len, void*) { return len; }
int Net_RecvPacket(u8*, void*) { return 0; }

// ---------------------------------------------------------------- camera / mic (unsupported)

void Camera_Start(int, void*) {}
void Camera_Stop(int, void*) {}

void Camera_CaptureFrame(int, u32* frame, int width, int height, bool yuv, void*)
{
    if (!frame || width <= 0 || height <= 0) return;
    // YUV frames pack two pixels per u32.
    const size_t words = static_cast<size_t>(yuv ? width / 2 : width) * static_cast<size_t>(height);
    std::memset(frame, 0, words * sizeof(u32));
}

void Mic_Start(void*) {}
void Mic_Stop(void*) {}

int Mic_ReadInput(s16* data, int maxlength, void*)
{
    if (!data || maxlength <= 0) return 0;
    std::memset(data, 0, sizeof(s16) * static_cast<size_t>(maxlength));
    return maxlength;
}

// ---------------------------------------------------------------- AAC (DSi only, unsupported)

struct AACDecoder {};

AACDecoder* AAC_Init() { return nullptr; }
void AAC_DeInit(AACDecoder* dec) { delete dec; }
bool AAC_Configure(AACDecoder*, int, int) { return false; }
bool AAC_DecodeFrame(AACDecoder*, const void*, int, void*, int) { return false; }

// ---------------------------------------------------------------- add-ons (unsupported)

bool Addon_KeyDown(KeyType, void*) { return false; }
void Addon_RumbleStart(u32, void*) {}
void Addon_RumbleStop(void*) {}
float Addon_MotionQuery(MotionQueryType type, void*)
{
    // Report gravity on Z so motion-pak games see a level device.
    return type == MotionQueryType::MotionAccelerationZ ? 1.0f : 0.0f;
}

// ---------------------------------------------------------------- dynamic libraries

DynamicLibrary* DynamicLibrary_Load(const char* lib)
{
    return reinterpret_cast<DynamicLibrary*>(SDL_LoadObject(lib));
}

void DynamicLibrary_Unload(DynamicLibrary* lib)
{
    if (lib) SDL_UnloadObject(lib);
}

void* DynamicLibrary_LoadFunction(DynamicLibrary* lib, const char* name)
{
    if (!lib) return nullptr;
    return SDL_LoadFunction(lib, name);
}

} // namespace melonDS::Platform
