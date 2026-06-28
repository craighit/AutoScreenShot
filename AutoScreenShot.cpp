#include <windows.h>
#include <shellapi.h>
#include <shlobj.h>
#include <string>
#include <sstream>
#include <fstream>
#include <iomanip>
#include <vector>
#include <chrono>

#ifndef CAPTUREBLT
#define CAPTUREBLT 0x40000000
#endif

#ifndef PW_RENDERFULLCONTENT
#define PW_RENDERFULLCONTENT 0x00000002
#endif

#ifndef DPI_AWARENESS_CONTEXT_PER_MONITOR_AWARE_V2
#define DPI_AWARENESS_CONTEXT_PER_MONITOR_AWARE_V2 ((DPI_AWARENESS_CONTEXT)-4)
#endif

// 全局变量
HWND hWnd = NULL;
UINT_PTR timerId = 1;
UINT_PTR cleanupTimerId = 2;
bool isRunning = false;
int intervalSeconds = 30;
bool autoStartEnabled = true;
int cleanupRetentionDays = 90;
std::string savePath;
std::string logPath;
std::string configPath;

// 函数声明
LRESULT CALLBACK WndProc(HWND, UINT, WPARAM, LPARAM);
void TakeScreenshot();
void StartScreenshot();
void StopScreenshot();
void LogMessage(const std::string& message);
void SetAutoStart();
void RemoveAutoStart();
void ApplyAutoStartSetting();
void CleanupOldScreenshots();
std::string GetSavePath();
std::string GetCurrentTimeString();
bool SaveBitmapToFile(HBITMAP hBitmap, const std::string& filePath);
bool LoadConfig();
bool SaveConfig();
std::string UnescapePath(const std::string& path);
void InitDpiAwareness();

// 窗口类名
const char* WINDOW_CLASS = "AutoScreenShotClass";

void InitDpiAwareness()
{
    HMODULE user32 = GetModuleHandleA("user32.dll");
    if (user32)
    {
        auto setDpiAwarenessContext = (BOOL(WINAPI*)(DPI_AWARENESS_CONTEXT))
            GetProcAddress(user32, "SetProcessDpiAwarenessContext");
        if (setDpiAwarenessContext &&
            setDpiAwarenessContext(DPI_AWARENESS_CONTEXT_PER_MONITOR_AWARE_V2))
        {
            return;
        }
    }
    SetProcessDPIAware();
}

int WINAPI WinMain(HINSTANCE hInstance, HINSTANCE hPrevInstance, LPSTR lpCmdLine, int nCmdShow)
{
    InitDpiAwareness();

    // 简单的启动测试
    std::ofstream testFile("startup_test.txt");
    testFile << "Program starting at: " << GetCurrentTimeString() << std::endl;
    testFile.close();
    
    // 创建调试日志文件
    std::ofstream debugLog("debug.log", std::ios::app);
    debugLog << "[" << GetCurrentTimeString() << "] Program starting..." << std::endl;
    
    // 检查是否已有实例运行
    HANDLE hMutex = CreateMutexA(NULL, TRUE, "AutoScreenShot_SingleInstance");
    if (GetLastError() == ERROR_ALREADY_EXISTS)
    {
        debugLog << "[" << GetCurrentTimeString() << "] Another instance already running, exiting." << std::endl;
        debugLog.close();
        return 0; // 静默退出，不显示任何消息
    }
    debugLog << "[" << GetCurrentTimeString() << "] Single instance check passed." << std::endl;

    // 获取配置文件路径
    char exePath[MAX_PATH];
    GetModuleFileNameA(NULL, exePath, MAX_PATH);
    std::string exeDir = std::string(exePath);
    debugLog << "[" << GetCurrentTimeString() << "] Full exe path: " << exeDir << std::endl;
    size_t lastSlash = exeDir.find_last_of("\\");
    if (lastSlash != std::string::npos) {
        exeDir = exeDir.substr(0, lastSlash + 1);
    }
    configPath = exeDir + "config.ini";
    debugLog << "[" << GetCurrentTimeString() << "] Config path: " << configPath << std::endl;

    // 加载配置
    if (!LoadConfig()) {
        debugLog << "[" << GetCurrentTimeString() << "] Failed to load config, using defaults." << std::endl;
        // 使用默认配置
        savePath = GetSavePath();
        intervalSeconds = 30;
        SaveConfig(); // 保存默认配置
    }
    debugLog << "[" << GetCurrentTimeString() << "] Save path: " << savePath << std::endl;
    debugLog << "[" << GetCurrentTimeString() << "] Interval: " << intervalSeconds << " seconds" << std::endl;

    // 相对路径基于 exe 目录解析，如 logs -> D:\tools\AutoScreenShot\logs
    while (savePath.size() >= 2 && savePath[0] == '.' && (savePath[1] == '\\' || savePath[1] == '/'))
        savePath.erase(0, 2);

    bool isAbsolutePath = savePath.size() >= 2 && savePath[1] == ':';
    if (!isAbsolutePath && !savePath.empty() && savePath[0] != '\\')
    {
        debugLog << "[" << GetCurrentTimeString() << "] Resolving relative path against exe directory." << std::endl;
        if (exeDir.back() == '\\')
            savePath = exeDir + savePath;
        else
            savePath = exeDir + "\\" + savePath;
        debugLog << "[" << GetCurrentTimeString() << "] Resolved save path: " << savePath << std::endl;
    }
    
    logPath = savePath + "\\screenshot.log";

    // 创建目录
    debugLog << "[" << GetCurrentTimeString() << "] Attempting to create directory: " << savePath << std::endl;
    DWORD attrs = GetFileAttributesA(savePath.c_str());
    if (!(attrs != INVALID_FILE_ATTRIBUTES && (attrs & FILE_ATTRIBUTE_DIRECTORY))) {
        int result = SHCreateDirectoryExA(NULL, savePath.c_str(), NULL);
        if (result != ERROR_SUCCESS && result != ERROR_ALREADY_EXISTS) {
            debugLog << "[" << GetCurrentTimeString() << "] Failed to create directory: " << savePath << " (error: " << result << ")" << std::endl;
            debugLog.close();
            return 1;
        }
        debugLog << "[" << GetCurrentTimeString() << "] Directory created successfully." << std::endl;
    } else {
        debugLog << "[" << GetCurrentTimeString() << "] Directory already exists." << std::endl;
    }

    // 注册窗口类
    WNDCLASSA wc = {};
    wc.lpfnWndProc = WndProc;
    wc.hInstance = hInstance;
    wc.lpszClassName = WINDOW_CLASS;
    wc.hIcon = LoadIcon(NULL, IDI_APPLICATION);
    wc.hCursor = LoadCursor(NULL, IDC_ARROW);
    wc.hbrBackground = (HBRUSH)(COLOR_WINDOW + 1);

    debugLog << "[" << GetCurrentTimeString() << "] About to register window class." << std::endl;
    if (!RegisterClassA(&wc))
    {
        DWORD error = GetLastError();
        debugLog << "[" << GetCurrentTimeString() << "] Failed to register window class. Error: " << error << std::endl;
        debugLog.close();
        return 1;
    }
    debugLog << "[" << GetCurrentTimeString() << "] Window class registered." << std::endl;

    // 创建隐藏窗口
    debugLog << "[" << GetCurrentTimeString() << "] About to create window." << std::endl;
    hWnd = CreateWindowA(WINDOW_CLASS, "AutoScreenShot", WS_OVERLAPPEDWINDOW,
        CW_USEDEFAULT, CW_USEDEFAULT, 100, 100, NULL, NULL, hInstance, NULL);

    if (!hWnd)
    {
        DWORD error = GetLastError();
        debugLog << "[" << GetCurrentTimeString() << "] Failed to create window. Error: " << error << std::endl;
        debugLog.close();
        return 1;
    }
    debugLog << "[" << GetCurrentTimeString() << "] Window created." << std::endl;

    // 隐藏窗口
    ShowWindow(hWnd, SW_HIDE);
    debugLog << "[" << GetCurrentTimeString() << "] Window hidden." << std::endl;

    ApplyAutoStartSetting();
    CleanupOldScreenshots();

    // 启动截屏
    StartScreenshot();
    debugLog << "[" << GetCurrentTimeString() << "] Screenshot started." << std::endl;

    // 记录启动日志
    LogMessage("程序启动成功");
    debugLog << "[" << GetCurrentTimeString() << "] Program started successfully." << std::endl;
    debugLog.close();

    // 消息循环
    MSG msg;
    while (GetMessage(&msg, NULL, 0, 0))
    {
        TranslateMessage(&msg);
        DispatchMessage(&msg);
    }

    // 清理
    ReleaseMutex(hMutex);
    CloseHandle(hMutex);

    return (int)msg.wParam;
}

LRESULT CALLBACK WndProc(HWND hWnd, UINT message, WPARAM wParam, LPARAM lParam)
{
    switch (message)
    {
    case WM_CREATE:
        return 0;

    case WM_TIMER:
        if (wParam == timerId && isRunning)
        {
            TakeScreenshot();
        }
        else if (wParam == cleanupTimerId)
        {
            CleanupOldScreenshots();
        }
        return 0;

    case WM_DESTROY:
        PostQuitMessage(0);
        return 0;
    }
    return DefWindowProc(hWnd, message, wParam, lParam);
}

void TakeScreenshot()
{
    try
    {
        int screenX = GetSystemMetrics(SM_XVIRTUALSCREEN);
        int screenY = GetSystemMetrics(SM_YVIRTUALSCREEN);
        int screenWidth = GetSystemMetrics(SM_CXVIRTUALSCREEN);
        int screenHeight = GetSystemMetrics(SM_CYVIRTUALSCREEN);

        HDC hdcScreen = GetDC(NULL);
        if (!hdcScreen)
        {
            LogMessage("截屏失败: 无法获取屏幕DC");
            return;
        }

        HDC hdcMem = CreateCompatibleDC(hdcScreen);
        if (!hdcMem)
        {
            ReleaseDC(NULL, hdcScreen);
            LogMessage("截屏失败: 无法创建内存DC");
            return;
        }

        HBITMAP hBitmap = CreateCompatibleBitmap(hdcScreen, screenWidth, screenHeight);
        if (!hBitmap)
        {
            DeleteDC(hdcMem);
            ReleaseDC(NULL, hdcScreen);
            LogMessage("截屏失败: 无法创建位图");
            return;
        }

        HBITMAP hOldBitmap = (HBITMAP)SelectObject(hdcMem, hBitmap);

        // CAPTUREBLT includes layered windows; virtual screen covers all monitors
        BOOL copied = BitBlt(hdcMem, 0, 0, screenWidth, screenHeight,
            hdcScreen, screenX, screenY, SRCCOPY | CAPTUREBLT);
        if (!copied)
        {
            HWND hDesktop = GetDesktopWindow();
            copied = PrintWindow(hDesktop, hdcMem, PW_RENDERFULLCONTENT);
        }
        if (!copied)
        {
            SelectObject(hdcMem, hOldBitmap);
            DeleteObject(hBitmap);
            DeleteDC(hdcMem);
            ReleaseDC(NULL, hdcScreen);
            LogMessage("截屏失败: 无法复制屏幕内容");
            return;
        }

        // 生成文件名
        std::string fileName = "screenshot_" + GetCurrentTimeString() + ".bmp";
        std::string filePath = savePath + "\\" + fileName;

        // 保存为BMP
        if (SaveBitmapToFile(hBitmap, filePath))
        {
            LogMessage("截屏成功: " + fileName);
        }
        else
        {
            LogMessage("截屏失败");
        }

        // 清理
        SelectObject(hdcMem, hOldBitmap);
        DeleteObject(hBitmap);
        DeleteDC(hdcMem);
        ReleaseDC(NULL, hdcScreen);
    }
    catch (...)
    {
        LogMessage("截屏失败");
    }
}

bool SaveBitmapToFile(HBITMAP hBitmap, const std::string& filePath)
{
    BITMAP bm;
    if (!GetObject(hBitmap, sizeof(bm), &bm))
        return false;

    int width = bm.bmWidth;
    int height = bm.bmHeight;
    int stride = ((width * 3 + 3) / 4) * 4;
    int imageSize = stride * height;

    BITMAPINFOHEADER bi = {};
    bi.biSize = sizeof(BITMAPINFOHEADER);
    bi.biWidth = width;
    bi.biHeight = -height;
    bi.biPlanes = 1;
    bi.biBitCount = 24;
    bi.biCompression = BI_RGB;
    bi.biSizeImage = imageSize;

    std::vector<BYTE> buffer(imageSize);

    HDC hdc = CreateCompatibleDC(NULL);
    if (!hdc)
        return false;

    HBITMAP hOldBitmap = (HBITMAP)SelectObject(hdc, hBitmap);
    if (!GetDIBits(hdc, hBitmap, 0, height, buffer.data(), (BITMAPINFO*)&bi, DIB_RGB_COLORS))
    {
        SelectObject(hdc, hOldBitmap);
        DeleteDC(hdc);
        return false;
    }

    SelectObject(hdc, hOldBitmap);
    DeleteDC(hdc);

    BITMAPFILEHEADER bfh = {};
    bfh.bfType = 0x4D42;
    bfh.bfSize = sizeof(BITMAPFILEHEADER) + sizeof(BITMAPINFOHEADER) + imageSize;
    bfh.bfOffBits = sizeof(BITMAPFILEHEADER) + sizeof(BITMAPINFOHEADER);

    std::ofstream file(filePath, std::ios::binary);
    if (!file.is_open())
        return false;

    bi.biHeight = height;
    file.write((char*)&bfh, sizeof(BITMAPFILEHEADER));
    file.write((char*)&bi, sizeof(BITMAPINFOHEADER));

    for (int y = height - 1; y >= 0; y--)
    {
        file.write((char*)&buffer[y * stride], stride);
    }

    file.close();
    return true;
}

void StartScreenshot()
{
    if (!isRunning)
    {
        isRunning = true;
        TakeScreenshot();
        SetTimer(hWnd, timerId, intervalSeconds * 1000, NULL);
        if (cleanupRetentionDays > 0)
            SetTimer(hWnd, cleanupTimerId, 24 * 60 * 60 * 1000, NULL);
        LogMessage("开始自动截屏");
    }
}

void StopScreenshot()
{
    if (isRunning)
    {
        isRunning = false;
        KillTimer(hWnd, timerId);
        LogMessage("停止自动截屏");
    }
}

void SetAutoStart()
{
    try
    {
        char exePath[MAX_PATH];
        GetModuleFileNameA(NULL, exePath, MAX_PATH);
        
        HKEY hKey;
        if (RegOpenKeyExA(HKEY_CURRENT_USER, "SOFTWARE\\Microsoft\\Windows\\CurrentVersion\\Run", 0, KEY_SET_VALUE, &hKey) == ERROR_SUCCESS)
        {
            RegSetValueExA(hKey, "AutoScreenShot", 0, REG_SZ, (BYTE*)exePath, strlen(exePath) + 1);
            RegCloseKey(hKey);
            LogMessage("设置开机启动成功");
        }
    }
    catch (...)
    {
        LogMessage("设置开机启动失败");
    }
}

void RemoveAutoStart()
{
    try
    {
        HKEY hKey;
        if (RegOpenKeyExA(HKEY_CURRENT_USER, "SOFTWARE\\Microsoft\\Windows\\CurrentVersion\\Run", 0, KEY_SET_VALUE, &hKey) == ERROR_SUCCESS)
        {
            RegDeleteValueA(hKey, "AutoScreenShot");
            RegCloseKey(hKey);
            LogMessage("已取消开机启动");
        }
    }
    catch (...)
    {
        LogMessage("取消开机启动失败");
    }
}

void ApplyAutoStartSetting()
{
    if (autoStartEnabled)
        SetAutoStart();
    else
        RemoveAutoStart();
}

void CleanupOldScreenshots()
{
    if (cleanupRetentionDays <= 0)
        return;

    FILETIME ftNow;
    GetSystemTimeAsFileTime(&ftNow);
    ULARGE_INTEGER now;
    now.LowPart = ftNow.dwLowDateTime;
    now.HighPart = ftNow.dwHighDateTime;
    ULONGLONG cutoff = now.QuadPart - (ULONGLONG)cleanupRetentionDays * 86400ULL * 10000000ULL;

    std::string pattern = savePath + "\\screenshot_*.bmp";
    WIN32_FIND_DATAA fd;
    HANDLE hFind = FindFirstFileA(pattern.c_str(), &fd);
    if (hFind == INVALID_HANDLE_VALUE)
        return;

    int deletedCount = 0;
    do
    {
        if (fd.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY)
            continue;

        ULARGE_INTEGER fileTime;
        fileTime.LowPart = fd.ftLastWriteTime.dwLowDateTime;
        fileTime.HighPart = fd.ftLastWriteTime.dwHighDateTime;
        if (fileTime.QuadPart >= cutoff)
            continue;

        std::string filePath = savePath + "\\" + fd.cFileName;
        if (DeleteFileA(filePath.c_str()))
            deletedCount++;
    } while (FindNextFileA(hFind, &fd));

    FindClose(hFind);

    if (deletedCount > 0)
        LogMessage("清理旧截图: 删除 " + std::to_string(deletedCount) + " 个文件");
}

std::string GetSavePath()
{
    char documentsPath[MAX_PATH];
    SHGetFolderPathA(NULL, CSIDL_MYDOCUMENTS, NULL, 0, documentsPath);
    return std::string(documentsPath) + "\\AutoScreenShot";
}

std::string GetCurrentTimeString()
{
    auto now = std::chrono::system_clock::now();
    auto time_t = std::chrono::system_clock::to_time_t(now);
    
    // 使用简单的字符串格式化
    char buffer[32];
    struct tm* timeinfo = localtime(&time_t);
    if (timeinfo != nullptr) {
        strftime(buffer, sizeof(buffer), "%Y%m%d_%H%M%S", timeinfo);
        return std::string(buffer);
    }
    return "unknown_time";
}

bool LoadConfig()
{
    std::ifstream configFile(configPath);
    if (!configFile.is_open())
        return false;

    std::string line;
    while (std::getline(configFile, line))
    {
        // 跳过注释行和空行
        if (line.empty() || line[0] == '#')
            continue;
            
        size_t pos = line.find('=');
        if (pos != std::string::npos)
        {
            std::string key = line.substr(0, pos);
            std::string value = line.substr(pos + 1);
            
            // 去除首尾空格
            key.erase(0, key.find_first_not_of(" \t"));
            key.erase(key.find_last_not_of(" \t") + 1);
            value.erase(0, value.find_first_not_of(" \t"));
            value.erase(value.find_last_not_of(" \t") + 1);

            if (key == "SavePath")
            {
                savePath = UnescapePath(value);
            }
            else if (key == "IntervalSeconds")
            {
                try {
                    intervalSeconds = std::stoi(value);
                    if (intervalSeconds < 1) intervalSeconds = 30;
                } catch (...) {
                    intervalSeconds = 30;
                }
            }
            else if (key == "AutoStart")
            {
                autoStartEnabled = (value == "1" || value == "true" || value == "True" || value == "yes");
            }
            else if (key == "CleanupRetentionDays")
            {
                try {
                    cleanupRetentionDays = std::stoi(value);
                    if (cleanupRetentionDays < 0) cleanupRetentionDays = 0;
                } catch (...) {
                    cleanupRetentionDays = 90;
                }
            }
        }
    }
    configFile.close();
    return true;
}

bool SaveConfig()
{
    std::ofstream configFile(configPath);
    if (!configFile.is_open())
        return false;

    configFile << "SavePath=" << savePath << std::endl;
    configFile << "IntervalSeconds=" << intervalSeconds << std::endl;
    configFile << "AutoStart=" << (autoStartEnabled ? 1 : 0) << std::endl;
    configFile << "CleanupRetentionDays=" << cleanupRetentionDays << std::endl;
    configFile.close();
    return true;
}

void LogMessage(const std::string& message)
{
    try
    {
        std::ofstream logFile(logPath, std::ios::app);
        if (logFile.is_open())
        {
            logFile << "[" << GetCurrentTimeString() << "] " << message << std::endl;
            logFile.close();
        }
    }
    catch (...)
    {
        // 忽略日志写入错误
    }
}

std::string UnescapePath(const std::string& path)
{
    std::string result;
    result.reserve(path.length());
    
    for (size_t i = 0; i < path.length(); i++)
    {
        if (path[i] == '\\' && i + 1 < path.length() && path[i + 1] == '\\')
        {
            // 遇到双反斜杠，转换为单反斜杠
            result += '\\';
            i++; // 跳过下一个反斜杠
        }
        else
        {
            result += path[i];
        }
    }
    
    return result;
}
