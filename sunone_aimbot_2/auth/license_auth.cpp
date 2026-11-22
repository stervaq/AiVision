#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <winhttp.h>

#include "license_auth.h"

#include <iostream>
#include <fstream>
#include <sstream>
#include <iomanip>
#include <filesystem>
#include <ctime>
#include <mutex>
#include <nlohmann/json.hpp>

#pragma comment(lib, "winhttp.lib")

using json = nlohmann::json;

namespace LicenseAuth {

static const std::string APP_NAME = "AiVision";
static const std::string OWNER_ID = "B0UgaF0owF";
static const std::string APP_SECRET = "5fac8cc7039952f511613e5a016398a1a4543302dba3371e3c519c2742ddc363";
static const std::string APP_VERSION = "1.0";
static const std::wstring API_HOST = L"keyauth.win";

static AuthResult g_cachedAuth;
static std::mutex g_authMutex;

static std::wstring ToWide(const std::string& str)
{
    if (str.empty()) return L"";
    int size = MultiByteToWideChar(CP_UTF8, 0, str.c_str(), -1, nullptr, 0);
    if (size <= 0) return L"";
    std::wstring wstr(size - 1, 0);
    MultiByteToWideChar(CP_UTF8, 0, str.c_str(), -1, &wstr[0], size);
    return wstr;
}

static std::string UrlEncode(const std::string& value)
{
    std::ostringstream escaped;
    escaped.fill('0');
    escaped << std::hex;
    for (char c : value)
    {
        if (isalnum((unsigned char)c) || c == '-' || c == '_' || c == '.' || c == '~')
        {
            escaped << c;
        }
        else
        {
            escaped << std::uppercase;
            escaped << '%' << std::setw(2) << int((unsigned char)c);
            escaped << std::nouppercase;
        }
    }
    return escaped.str();
}

static std::string Trim(const std::string& str)
{
    auto start = str.find_first_not_of(" \t\r\n");
    if (start == std::string::npos) return "";
    auto end = str.find_last_not_of(" \t\r\n");
    return str.substr(start, end - start + 1);
}

static std::filesystem::path GetLicenseFilePath()
{
    wchar_t exePath[MAX_PATH]{};
    if (GetModuleFileNameW(nullptr, exePath, MAX_PATH) > 0)
    {
        return std::filesystem::path(exePath).parent_path() / "license.key";
    }
    return std::filesystem::current_path() / "license.key";
}

static std::string HttpsGet(const std::wstring& host, const std::wstring& path)
{
    std::string response;
    HINTERNET hSession = WinHttpOpen(L"AiVision-Security/1.0",
                                     WINHTTP_ACCESS_TYPE_DEFAULT_PROXY,
                                     WINHTTP_NO_PROXY_NAME,
                                     WINHTTP_NO_PROXY_BYPASS, 0);
    if (!hSession) return "";

    // 8-second timeouts for connect, send, receive
    WinHttpSetTimeouts(hSession, 8000, 8000, 8000, 8000);

    HINTERNET hConnect = WinHttpConnect(hSession, host.c_str(), INTERNET_DEFAULT_HTTPS_PORT, 0);
    if (!hConnect)
    {
        WinHttpCloseHandle(hSession);
        return "";
    }

    HINTERNET hRequest = WinHttpOpenRequest(hConnect, L"GET", path.c_str(),
                                           nullptr, WINHTTP_NO_REFERER,
                                           WINHTTP_DEFAULT_ACCEPT_TYPES,
                                           WINHTTP_FLAG_SECURE);
    if (!hRequest)
    {
        WinHttpCloseHandle(hConnect);
        WinHttpCloseHandle(hSession);
        return "";
    }

    if (WinHttpSendRequest(hRequest, WINHTTP_NO_ADDITIONAL_HEADERS, 0,
                           WINHTTP_NO_REQUEST_DATA, 0, 0, 0) &&
        WinHttpReceiveResponse(hRequest, nullptr))
    {
        DWORD dwSize = 0;
        do
        {
            DWORD dwDownloaded = 0;
            if (!WinHttpQueryDataAvailable(hRequest, &dwSize) || dwSize == 0) break;

            std::vector<char> buffer(dwSize + 1);
            if (WinHttpReadData(hRequest, buffer.data(), dwSize, &dwDownloaded))
            {
                response.append(buffer.data(), dwDownloaded);
            }
        } while (dwSize > 0);
    }

    WinHttpCloseHandle(hRequest);
    WinHttpCloseHandle(hConnect);
    WinHttpCloseHandle(hSession);
    return response;
}

std::string GetHWID()
{
    std::string guid;
    HKEY hKey = nullptr;
    if (RegOpenKeyExA(HKEY_LOCAL_MACHINE, "SOFTWARE\\Microsoft\\Cryptography", 0, KEY_READ | KEY_WOW64_64KEY, &hKey) == ERROR_SUCCESS)
    {
        char szBuffer[256]{};
        DWORD dwSize = sizeof(szBuffer);
        if (RegQueryValueExA(hKey, "MachineGuid", nullptr, nullptr, (LPBYTE)szBuffer, &dwSize) == ERROR_SUCCESS)
        {
            guid = szBuffer;
        }
        RegCloseKey(hKey);
    }

    DWORD volSerial = 0;
    GetVolumeInformationA("C:\\", nullptr, 0, &volSerial, nullptr, nullptr, nullptr, 0);

    if (guid.empty())
    {
        guid = "AIVISION-STATIC-DEVICE-ID-DEFAULT";
    }

    char serialBuf[32]{};
    snprintf(serialBuf, sizeof(serialBuf), "-%08X", volSerial);
    guid += serialBuf;

    while (guid.length() < 24)
    {
        guid += "-HWID";
    }

    return guid;
}

static std::string FormatTimestamp(long long ts)
{
    if (ts <= 0 || ts > 2000000000LL)
    {
        return "Lifetime (Permanent)";
    }
    std::time_t t = static_cast<std::time_t>(ts);
    std::tm tmBuf{};
    if (localtime_s(&tmBuf, &t) == 0)
    {
        char dateBuf[64]{};
        std::strftime(dateBuf, sizeof(dateBuf), "%d.%m.%Y %H:%M", &tmBuf);
        return dateBuf;
    }
    return std::to_string(ts);
}

AuthResult ValidateKey(const std::string& key)
{
    AuthResult result;
    result.key = key;

    std::string trimmedKey = Trim(key);
    if (trimmedKey.empty())
    {
        result.message = "License key cannot be empty.";
        return result;
    }

    // Step 1: Session initialization
    std::string initUrl = "/api/1.3/?type=init&ver=" + UrlEncode(APP_VERSION) +
                          "&name=" + UrlEncode(APP_NAME) +
                          "&ownerid=" + UrlEncode(OWNER_ID);
    std::string initResp = HttpsGet(API_HOST, ToWide(initUrl));

    if (initResp.empty())
    {
        result.message = "Could not connect to authentication server. Check your internet connection.";
        return result;
    }

    std::string sessionId;
    try
    {
        auto initJson = json::parse(initResp);
        if (!initJson.value("success", false))
        {
            result.message = "Server initialization failed: " + initJson.value("message", "Unknown error");
            return result;
        }
        sessionId = initJson.value("sessionid", "");
    }
    catch (const std::exception& ex)
    {
        result.message = std::string("Malformed server response during init: ") + ex.what();
        return result;
    }

    if (sessionId.empty())
    {
        result.message = "Server did not return a valid session ID.";
        return result;
    }

    // Step 2: License validation & HWID binding
    std::string hwid = GetHWID();
    result.hwid = hwid;

    std::string licUrl = "/api/1.3/?type=license&key=" + UrlEncode(trimmedKey) +
                         "&sessionid=" + UrlEncode(sessionId) +
                         "&name=" + UrlEncode(APP_NAME) +
                         "&ownerid=" + UrlEncode(OWNER_ID) +
                         "&hwid=" + UrlEncode(hwid);

    std::string licResp = HttpsGet(API_HOST, ToWide(licUrl));
    if (licResp.empty())
    {
        result.message = "Could not connect to server during license verification.";
        return result;
    }

    try
    {
        auto licJson = json::parse(licResp);
        if (licJson.value("success", false))
        {
            result.success = true;
            result.message = licJson.value("message", "Authenticated successfully.");
            result.expiry = "Active";

            if (licJson.contains("info") && licJson["info"].is_object())
            {
                const auto& info = licJson["info"];
                if (info.contains("subscriptions") && info["subscriptions"].is_array() && !info["subscriptions"].empty())
                {
                    const auto& sub = info["subscriptions"][0];
                    if (sub.contains("expiry"))
                    {
                        if (sub["expiry"].is_number())
                        {
                            result.expiry = FormatTimestamp(sub["expiry"].get<long long>());
                        }
                        else if (sub["expiry"].is_string())
                        {
                            try
                            {
                                long long ts = std::stoll(sub["expiry"].get<std::string>());
                                result.expiry = FormatTimestamp(ts);
                            }
                            catch (...)
                            {
                                result.expiry = sub["expiry"].get<std::string>();
                            }
                        }
                    }
                }
            }
        }
        else
        {
            result.success = false;
            result.message = licJson.value("message", "Invalid license key.");
        }
    }
    catch (const std::exception& ex)
    {
        result.success = false;
        result.message = std::string("Malformed server response during login: ") + ex.what();
    }

    return result;
}

bool VerifyLicense()
{
    auto licPath = GetLicenseFilePath();
    std::string storedKey;

    if (std::filesystem::exists(licPath))
    {
        std::ifstream file(licPath);
        if (file)
        {
            std::getline(file, storedKey);
            storedKey = Trim(storedKey);
        }
    }

    // Attempt automatic login if key file exists
    if (!storedKey.empty())
    {
        std::cout << "[License] Verifying stored license with KeyAuth servers..." << std::endl;
        AuthResult res = ValidateKey(storedKey);
        if (res.success)
        {
            std::cout << "[License] Status      : ACTIVE" << std::endl;
            std::cout << "[License] Expiration  : " << res.expiry << std::endl;
            std::cout << "[License] HWID        : " << res.hwid.substr(0, 16) << "..." << std::endl;

            std::lock_guard<std::mutex> lock(g_authMutex);
            g_cachedAuth = res;
            return true;
        }

        std::cout << "[License] Verification failed: " << res.message << std::endl;
        std::cout << "[License] Stored license is no longer valid." << std::endl;
    }

    // Prompt user for a new license key
    std::cout << "\n================================================================================" << std::endl;
    std::cout << "                                A I   V I S I O N                               " << std::endl;
    std::cout << "                         License Activation Required                            " << std::endl;
    std::cout << "================================================================================" << std::endl;
    std::cout << "HWID: " << GetHWID() << std::endl;
    std::cout << "\nPlease enter your license key (or press Enter to exit):\n> ";

    std::string userKey;
    std::getline(std::cin, userKey);
    userKey = Trim(userKey);

    if (userKey.empty())
    {
        std::cout << "[License] No key entered. Exiting." << std::endl;
        return false;
    }

    std::cout << "[License] Contacting KeyAuth server..." << std::endl;
    AuthResult res = ValidateKey(userKey);

    if (res.success)
    {
        std::cout << "\n[License] Success! License activated." << std::endl;
        std::cout << "[License] Expiration : " << res.expiry << std::endl;
        std::cout << "[License] Bound to this machine.\n" << std::endl;

        // Save key to file
        std::ofstream out(licPath);
        if (out)
        {
            out << userKey << std::endl;
        }

        std::lock_guard<std::mutex> lock(g_authMutex);
        g_cachedAuth = res;
        return true;
    }

    std::cout << "\n[License] Activation Error: " << res.message << std::endl;
    std::cout << "\nPress Enter to exit...";
    std::cin.get();
    return false;
}

AuthResult GetCachedAuthInfo()
{
    std::lock_guard<std::mutex> lock(g_authMutex);
    return g_cachedAuth;
}

} // namespace LicenseAuth
