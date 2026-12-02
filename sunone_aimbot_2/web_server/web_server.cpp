#define _WIN32_WINNT 0x0A00
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#ifndef NOMINMAX
#define NOMINMAX
#endif

#include <windows.h>
#include <shobjidl.h>
#include <shellapi.h>

#include "web_server.h"
#include "embedded_html.h"
#include "../auth/license_auth.h"
#include "../modules/makcu/include/serialport.h"
#include "sunone_aimbot_2.h"
#include "capture/capture.h"
#include "overlay/node_editor.h"
#include "runtime/thread_loops.h"

#include <nlohmann/json.hpp>
#include <httplib.h>

#include <iostream>
#include <fstream>
#include <sstream>
#include <string>
#include <vector>
#include <thread>
#include <atomic>
#include <filesystem>
#include <regex>

using json = nlohmann::json;

namespace WebUI {

static httplib::Server* g_server = nullptr;
static std::thread g_serverThread;
static std::atomic<bool> g_isRunning(false);

static const char* CONFIG_FILE = "node_graphs.ini";
static const char* CONFIG_INI_FILE = "config.ini";
static const char* PROFILES_DIR = "profiles";
static const char* HTML_FILE = "web_ui.html";

static std::filesystem::path GetExeDir() {
    wchar_t exePath[MAX_PATH]{};
    if (GetModuleFileNameW(nullptr, exePath, MAX_PATH) > 0) {
        return std::filesystem::path(exePath).parent_path();
    }
    return std::filesystem::current_path();
}

static std::filesystem::path ResolvePath(const std::string& filename) {
    if (std::filesystem::exists(filename)) {
        return filename;
    }
    auto p = GetExeDir() / filename;
    if (std::filesystem::exists(p)) {
        return p;
    }
    return filename;
}

static std::string GetHtmlContent() {
    auto path = ResolvePath(HTML_FILE);
    if (std::filesystem::exists(path)) {
        std::ifstream f(path, std::ios::binary);
        if (f) {
            std::stringstream ss;
            ss << f.rdbuf();
            return ss.str();
        }
    }
    return GetEmbeddedHtml();
}

static std::vector<std::string> GetProfilesList() {
    std::vector<std::string> profiles;
    auto dir = ResolvePath(PROFILES_DIR);
    if (std::filesystem::exists(dir)) {
        for (const auto& entry : std::filesystem::directory_iterator(dir)) {
            if (entry.is_regular_file() && entry.path().extension() == ".ini") {
                profiles.push_back(entry.path().stem().string());
            }
        }
    }
    std::sort(profiles.begin(), profiles.end());
    return profiles;
}

static json LoadConfigJson() {
    json params = json::object();
    int filterClassA = 0;
    int filterClassB = 1;
    int filterClassBEnabled = 1;
    std::ifstream file(ResolvePath(CONFIG_FILE));
    if (file) {
        std::string line;
        std::string currentPage = "Aim Graph";
        int currentNode = 1;

        std::regex pageRegex(R"(^\s*PAGE\s+\d+\s+\d+\s+\d+\s+\"([^\"]+)\")");
        std::regex nodeRegex(R"(^\s*NODE\s+(\d+))");
        std::regex paramRegex(R"(^\s*PARAM\s+\"([^\"]+)\"\s+(.+)$)");
        std::regex textRegex(R"(^\s*TEXT\s+\"([^\"]+)\"\s+\"([^\"]*)\")");

        while (std::getline(file, line)) {
            std::smatch match;
            if (std::regex_search(line, match, pageRegex)) {
                currentPage = match[1].str();
                continue;
            }
            if (std::regex_search(line, match, nodeRegex)) {
                currentNode = std::stoi(match[1].str());
                continue;
            }

            if (std::regex_search(line, match, paramRegex)) {
                std::string k = match[1].str();
                std::string v = match[2].str();
                // strip trailing \r or spaces
                v = std::regex_replace(v, std::regex(R"(\r|\s+$)"), "");

                if (currentPage == "Aim Graph") {
                    if (currentNode == 38 && (k == "sens" || k == "yaw" || k == "pitch" || k == "fov_x" || k == "fov_y")) {
                        params["aim_" + k] = v;
                    } else if (currentNode == 28 && (k == "head_y_offset" || k == "body_y_offset")) {
                        params["aim_" + k] = v;
                    } else if (currentNode == 30) {
                        try {
                            if (k == "class_a") filterClassA = std::stoi(v);
                            else if (k == "class_b") filterClassB = std::stoi(v);
                            else if (k == "class_b_enabled") filterClassBEnabled = std::stoi(v);
                        } catch (...) {}
                    } else if (currentNode == 9 && (k == "min_speed" || k == "max_speed" || k == "near_radius" || k == "snap_radius" || k == "snap_boost" || k == "exponent")) {
                        params["speed_" + k] = v;
                    } else if (currentNode == 11 && (k == "enabled" || k == "wind_G" || k == "wind_W" || k == "wind_M" || k == "wind_D")) {
                        params["wind_" + k] = v;
                    }
                } else if (currentPage == "Vision") {
                    if (currentNode == 13 && k == "game_overlay_max_fps") {
                        params["vis_overlay_fps"] = v;
                    } else if (currentNode == 16 && k == "game_overlay_draw_boxes") {
                        params["vis_draw_boxes"] = v;
                    } else if (currentNode == 16 && k == "game_overlay_box_thickness") {
                        params["vis_box_thickness"] = v;
                    } else if (currentNode == 17 && k == "game_overlay_draw_circle_fov") {
                        params["vis_draw_circle"] = v;
                    } else if (currentNode == 18 && k == "game_overlay_draw_future") {
                        params["vis_draw_future"] = v;
                    } else if (currentNode == 21 && k == "game_overlay_show_target_correction") {
                        params["vis_show_correction"] = v;
                    } else if (currentNode == 30 && (k == "enabled" || k == "auto_label_data" || k == "collect_save_every_n_frames" || k == "collect_only_when_aimbot_running" || k == "collect_jpeg_quality")) {
                        params["data_" + k] = v;
                    } else if (currentNode == 1 && (k == "detection_resolution" || k == "capture_fps")) {
                        params["vision_" + k] = v;
                    } else if (currentNode == 2 && (k == "model_path" || k == "confidence_threshold")) {
                        params["vision_" + k] = v;
                    }
                }
            } else if (std::regex_search(line, match, textRegex)) {
                std::string k = match[1].str();
                std::string v = match[2].str();
                if (currentPage == "Vision" && currentNode == 30 && k == "collect_output_dir") {
                    params["data_collect_output_dir"] = v;
                }
            }
        }
    }

    if (filterClassBEnabled != 0) {
        params["aim_target_team"] = "all";
    } else if (filterClassA == 0) {
        params["aim_target_team"] = "ct";
    } else {
        params["aim_target_team"] = "t";
    }
    (void)filterClassB;

    // Read input_method and Makcu settings from config.ini
    std::string inputMethod = "WIN32";
    std::string makcuPort = "COM0";
    bool makcuEnableKeys = false;
    try {
        auto iniPath = ResolvePath(CONFIG_INI_FILE);
        std::ifstream iniFile(iniPath);
        if (iniFile) {
            std::string l;
            std::regex imRegex(R"(^\s*input_method\s*=\s*([A-Za-z0-9_]+))");
            std::regex mpRegex(R"(^\s*makcu_port\s*=\s*([A-Za-z0-9_]+))");
            std::regex mekRegex(R"(^\s*makcu_enable_keys\s*=\s*([A-Za-z0-9_]+))");
            while (std::getline(iniFile, l)) {
                std::smatch match;
                if (std::regex_search(l, match, imRegex)) {
                    inputMethod = match[1].str();
                } else if (std::regex_search(l, match, mpRegex)) {
                    makcuPort = match[1].str();
                } else if (std::regex_search(l, match, mekRegex)) {
                    std::string v = match[1].str();
                    makcuEnableKeys = (v == "true" || v == "1" || v == "TRUE");
                }
            }
        }
    } catch (...) {}
    params["app_input_method"] = inputMethod;
    params["app_makcu_port"] = makcuPort;
    params["app_makcu_enable_keys"] = makcuEnableKeys ? "1" : "0";

    bool makcuConnected = false;
    {
        std::lock_guard<std::mutex> deviceLock(inputDevicesMutex);
        makcuConnected = (makcuSerial && makcuSerial->isOpen());
    }

    std::vector<std::string> comPorts;
    std::vector<std::string> makcuPorts;
    try {
        comPorts = makcu::SerialPort::getAvailablePorts();
        makcuPorts = makcu::SerialPort::findMakcuPorts();
    } catch (...) {}

    json root;
    root["params"] = params;
    root["profiles"] = GetProfilesList();
    root["com_ports"] = comPorts;
    root["makcu_ports"] = makcuPorts;
    root["makcu_connected"] = makcuConnected;
    return root;
}

static void TriggerApplicationReload() {
    bool applicationLoaded = false;
    {
        std::lock_guard<std::mutex> lock(configMutex);
        const Config previous = config;
        applicationLoaded = config.reloadApplicationSettings();
        if (applicationLoaded && !config.sameInputDeviceSettings(previous)) {
            input_method_changed.store(true);
        }
    }
    NodeEditor_RequestReload(applicationLoaded ? "" : "Could not reload application settings from config.ini.");
}

static bool SaveConfigJson(const json& payload) {
    auto configPath = ResolvePath(CONFIG_FILE);
    std::ifstream file(configPath);
    if (!file) return false;

    std::vector<std::string> lines;
    std::string line;
    while (std::getline(file, line)) {
        lines.push_back(line);
    }
    file.close();

    std::string currentPage = "Aim Graph";
    int currentNode = 1;

    std::regex pageRegex(R"(^\s*PAGE\s+\d+\s+\d+\s+\d+\s+\"([^\"]+)\")");
    std::regex nodeRegex(R"(^\s*NODE\s+(\d+))");
    std::regex paramRegex(R"(^\s*PARAM\s+\"([^\"]+)\")");
    std::regex textRegex(R"(^\s*TEXT\s+\"([^\"]+)\")");

    std::string savedCollectDir = "";
    bool isTeamsHeadModel = false;
    std::regex modelTextRegex(R"(^\s*TEXT\s+\"model_path\"\s+\"([^\"]*)\")");
    for (const auto& l : lines) {
        std::smatch mm;
        if (std::regex_search(l, mm, modelTextRegex)) {
            std::string mp = mm[1].str();
            if (mp.find("teams") != std::string::npos || mp.find("cs_v5") != std::string::npos) {
                isTeamsHeadModel = true;
            }
            break;
        }
    }

    bool hasTeamTarget = payload.contains("aim_target_team");
    std::string targetTeam = "all";
    if (hasTeamTarget) {
        targetTeam = payload["aim_target_team"].is_string()
            ? payload["aim_target_team"].get<std::string>()
            : payload["aim_target_team"].dump();
    }
    int teamClassA = 0, teamClassB = 1, teamClassBEnabled = 1;
    if (targetTeam == "ct") {
        teamClassA = 0; teamClassB = 1; teamClassBEnabled = 0;
    } else if (targetTeam == "t") {
        teamClassA = 1; teamClassB = 1; teamClassBEnabled = 0;
    }

    for (size_t i = 0; i < lines.size(); ++i) {
        std::smatch match;
        if (std::regex_search(lines[i], match, pageRegex)) {
            currentPage = match[1].str();
            continue;
        }
        if (std::regex_search(lines[i], match, nodeRegex)) {
            currentNode = std::stoi(match[1].str());
            continue;
        }

        if (std::regex_search(lines[i], match, paramRegex)) {
            std::string k = match[1].str();
            std::string mappedKey = "";
            std::string directVal = "";

            if (currentPage == "Aim Graph") {
                if (currentNode == 38 && (k == "sens" || k == "yaw" || k == "pitch" || k == "fov_x" || k == "fov_y")) {
                    mappedKey = "aim_" + k;
                } else if (currentNode == 4 || currentNode == 8 || currentNode == 28) {
                    if (k == "head_y_offset") {
                        mappedKey = "aim_head_y_offset";
                    } else if (k == "body_y_offset") {
                        if (payload.contains("aim_body_y_offset")) {
                            mappedKey = "aim_body_y_offset";
                        } else if (isTeamsHeadModel && payload.contains("aim_head_y_offset")) {
                            // Keep both class 0 (ct_head) and class 1 (t_head) aligned on 2-class head models.
                            mappedKey = "aim_head_y_offset";
                        }
                    }
                } else if (currentNode == 30 && hasTeamTarget) {
                    if (k == "class_a") directVal = std::to_string(teamClassA);
                    else if (k == "class_b") directVal = std::to_string(teamClassB);
                    else if (k == "class_b_enabled") directVal = std::to_string(teamClassBEnabled);
                } else if (currentNode == 9 && (k == "min_speed" || k == "max_speed" || k == "near_radius" || k == "snap_radius" || k == "snap_boost" || k == "exponent")) {
                    mappedKey = "speed_" + k;
                } else if (currentNode == 11 && (k == "enabled" || k == "wind_G" || k == "wind_W" || k == "wind_M" || k == "wind_D")) {
                    mappedKey = "wind_" + k;
                }
            } else if (currentPage == "Auto Shoot") {
                if (currentNode == 30 && hasTeamTarget) {
                    if (k == "class_a") directVal = std::to_string(teamClassA);
                    else if (k == "class_b") directVal = std::to_string(teamClassB);
                    else if (k == "class_b_enabled") directVal = std::to_string(teamClassBEnabled);
                }
            } else if (currentPage == "Vision") {
                if (currentNode == 13 && k == "game_overlay_max_fps") {
                    mappedKey = "vis_overlay_fps";
                } else if (currentNode == 16 && k == "game_overlay_draw_boxes") {
                    mappedKey = "vis_draw_boxes";
                } else if (currentNode == 16 && k == "game_overlay_box_thickness") {
                    mappedKey = "vis_box_thickness";
                } else if (currentNode == 17 && k == "game_overlay_draw_circle_fov") {
                    mappedKey = "vis_draw_circle";
                } else if (currentNode == 18 && k == "game_overlay_draw_future") {
                    mappedKey = "vis_draw_future";
                } else if (currentNode == 21 && k == "game_overlay_show_target_correction") {
                    mappedKey = "vis_show_correction";
                } else if (currentNode == 30 && (k == "enabled" || k == "auto_label_data" || k == "collect_save_every_n_frames" || k == "collect_only_when_aimbot_running" || k == "collect_jpeg_quality")) {
                    mappedKey = "data_" + k;
                } else if (currentNode == 1 && (k == "detection_resolution" || k == "capture_fps")) {
                    mappedKey = "vision_" + k;
                } else if (currentNode == 2 && (k == "model_path" || k == "confidence_threshold")) {
                    mappedKey = "vision_" + k;
                }
            }

            if (!directVal.empty()) {
                lines[i] = "PARAM \"" + k + "\" " + directVal;
            } else if (!mappedKey.empty() && payload.contains(mappedKey)) {
                std::string val = payload[mappedKey].is_string() ? payload[mappedKey].get<std::string>() : payload[mappedKey].dump();
                if (val.size() >= 2 && val.front() == '"' && val.back() == '"') {
                    val = val.substr(1, val.size() - 2);
                }

                if (mappedKey == "aim_sens") {
                    try {
                        float fval = std::stof(val);
                        if (fval < 0.01f) fval = 0.01f;
                        std::ostringstream ss;
                        ss << fval;
                        val = ss.str();
                    } catch (...) {}
                }

                lines[i] = "PARAM \"" + k + "\" " + val;
            }
        } else if (std::regex_search(lines[i], match, textRegex)) {
            std::string k = match[1].str();
            if (currentPage == "Vision" && currentNode == 30 && k == "collect_output_dir" && payload.contains("data_collect_output_dir")) {
                std::string val = payload["data_collect_output_dir"].is_string() ? payload["data_collect_output_dir"].get<std::string>() : payload["data_collect_output_dir"].dump();
                if (val.size() >= 2 && val.front() == '"' && val.back() == '"') {
                    val = val.substr(1, val.size() - 2);
                }
                std::replace(val.begin(), val.end(), '\\', '/');
                lines[i] = "TEXT \"" + k + "\" \"" + val + "\"";
                savedCollectDir = val;
            }
        }
    }

    std::ofstream outFile(configPath, std::ios::binary);
    if (!outFile) return false;
    for (const auto& l : lines) {
        outFile << l << "\n";
    }
    outFile.close();

    // Sync config.ini if collect_output_dir or collect_data_while_playing changed
    auto iniPath = ResolvePath(CONFIG_INI_FILE);
    if (std::filesystem::exists(iniPath)) {
        try {
            std::ifstream iniIn(iniPath);
            std::string iniContent((std::istreambuf_iterator<char>(iniIn)), std::istreambuf_iterator<char>());
            iniIn.close();

            if (payload.contains("data_collect_output_dir")) {
                iniContent = std::regex_replace(
                    iniContent,
                    std::regex(R"(collect_output_dir\s*=.*)"),
                    "collect_output_dir = " + savedCollectDir
                );
            }

            if (payload.contains("data_enabled")) {
                std::string enVal = (payload["data_enabled"] == "1" || payload["data_enabled"] == 1) ? "true" : "false";
                iniContent = std::regex_replace(
                    iniContent,
                    std::regex(R"(collect_data_while_playing\s*=.*)"),
                    "collect_data_while_playing = " + enVal
                );
            }

            if (payload.contains("app_input_method") && payload["app_input_method"].is_string()) {
                std::string mVal = payload["app_input_method"].get<std::string>();
                mVal = std::regex_replace(mVal, std::regex(R"([^A-Za-z0-9_])"), "");
                if (!mVal.empty()) {
                    iniContent = std::regex_replace(
                        iniContent,
                        std::regex(R"(input_method\s*=.*)"),
                        "input_method = " + mVal
                    );
                }
            }

            if (payload.contains("app_makcu_port") && payload["app_makcu_port"].is_string()) {
                std::string mpVal = payload["app_makcu_port"].get<std::string>();
                mpVal = std::regex_replace(mpVal, std::regex(R"([^A-Za-z0-9_])"), "");
                if (!mpVal.empty()) {
                    if (std::regex_search(iniContent, std::regex(R"(makcu_port\s*=.*)"))) {
                        iniContent = std::regex_replace(
                            iniContent,
                            std::regex(R"(makcu_port\s*=.*)"),
                            "makcu_port = " + mpVal
                        );
                    } else {
                        iniContent += "\nmakcu_port = " + mpVal + "\n";
                    }
                }
            }

            if (payload.contains("app_makcu_enable_keys")) {
                std::string ekVal = (payload["app_makcu_enable_keys"] == "1" || payload["app_makcu_enable_keys"] == 1 || payload["app_makcu_enable_keys"] == true) ? "true" : "false";
                if (std::regex_search(iniContent, std::regex(R"(makcu_enable_keys\s*=.*)"))) {
                    iniContent = std::regex_replace(
                        iniContent,
                        std::regex(R"(makcu_enable_keys\s*=.*)"),
                        "makcu_enable_keys = " + ekVal
                    );
                } else {
                    iniContent += "\nmakcu_enable_keys = " + ekVal + "\n";
                }
            }

            std::ofstream iniOut(iniPath);
            iniOut << iniContent;
        } catch (...) {}
    }

    TriggerApplicationReload();
    return true;
}

static std::string PickFolderNative() {
    std::string result = "";
    HRESULT hr = CoInitializeEx(NULL, COINIT_APARTMENTTHREADED | COINIT_DISABLE_OLE1DDE);
    IFileOpenDialog *pFileDialog = NULL;
    if (SUCCEEDED(CoCreateInstance(CLSID_FileOpenDialog, NULL, CLSCTX_ALL, IID_IFileOpenDialog, reinterpret_cast<void**>(&pFileDialog)))) {
        DWORD dwOptions;
        if (SUCCEEDED(pFileDialog->GetOptions(&dwOptions))) {
            pFileDialog->SetOptions(dwOptions | FOS_PICKFOLDERS | FOS_FORCEFILESYSTEM);
        }
        if (SUCCEEDED(pFileDialog->Show(NULL))) {
            IShellItem *pItem = NULL;
            if (SUCCEEDED(pFileDialog->GetResult(&pItem))) {
                PWSTR pszFilePath = NULL;
                if (SUCCEEDED(pItem->GetDisplayName(SIGDN_FILESYSPATH, &pszFilePath))) {
                    int len = WideCharToMultiByte(CP_UTF8, 0, pszFilePath, -1, NULL, 0, NULL, NULL);
                    if (len > 0) {
                        result.resize(len - 1);
                        WideCharToMultiByte(CP_UTF8, 0, pszFilePath, -1, &result[0], len, NULL, NULL);
                    }
                    CoTaskMemFree(pszFilePath);
                }
                pItem->Release();
            }
        }
        pFileDialog->Release();
    }
    CoUninitialize();
    std::replace(result.begin(), result.end(), '\\', '/');
    return result;
}

static void TriggerApplicationExit() {
    shouldExit.store(true);
    gameOverlayShouldExit.store(true);
    detectionBuffer.cv.notify_all();
    frameCV.notify_all();
}

void StartWebServer(int port) {
    if (g_isRunning.load()) return;

    std::filesystem::create_directories(PROFILES_DIR);

    g_server = new httplib::Server();

    // Serve HTML
    g_server->Get("/", [](const httplib::Request&, httplib::Response& res) {
        res.set_content(GetHtmlContent(), "text/html; charset=utf-8");
    });

    // API: Read config
    g_server->Get("/api/config", [](const httplib::Request&, httplib::Response& res) {
        json cfg = LoadConfigJson();
        res.set_content(cfg.dump(), "application/json; charset=utf-8");
    });

    // API: Save config
    g_server->Post("/api/save", [](const httplib::Request& req, httplib::Response& res) {
        try {
            json body = json::parse(req.body);
            if (SaveConfigJson(body)) {
                res.set_content(R"({"status":"ok","message":"Settings saved and applied!"})", "application/json; charset=utf-8");
            } else {
                res.status = 500;
                res.set_content(R"({"status":"error","message":"Failed to write node_graphs.ini"})", "application/json; charset=utf-8");
            }
        } catch (const std::exception& ex) {
            res.status = 400;
            res.set_content(std::string(R"({"status":"error","message":")") + ex.what() + "\"}", "application/json; charset=utf-8");
        }
    });

    // API: Load profile
    g_server->Post("/api/profile/load", [](const httplib::Request& req, httplib::Response& res) {
        try {
            json body = json::parse(req.body);
            std::string name = body.value("name", "");
            if (!name.empty()) {
                auto src = ResolvePath(PROFILES_DIR) / (name + ".ini");
                auto targetConfig = ResolvePath(CONFIG_FILE);
                if (std::filesystem::exists(src)) {
                    std::filesystem::copy_file(src, targetConfig, std::filesystem::copy_options::overwrite_existing);
                    TriggerApplicationReload();
                    res.set_content(R"({"status":"ok"})", "application/json; charset=utf-8");
                    return;
                }
            }
            res.status = 404;
            res.set_content(R"({"status":"error","message":"Profile not found"})", "application/json; charset=utf-8");
        } catch (const std::exception& ex) {
            res.status = 400;
            res.set_content(std::string(R"({"status":"error","message":")") + ex.what() + "\"}", "application/json; charset=utf-8");
        }
    });

    // API: Save preset
    g_server->Post("/api/profile/save_as", [](const httplib::Request& req, httplib::Response& res) {
        try {
            json body = json::parse(req.body);
            std::string name = body.value("name", "");
            // Sanitize name
            name = std::regex_replace(name, std::regex(R"([^\w\s\-\.])"), "");
            auto currentConfig = ResolvePath(CONFIG_FILE);
            if (!name.empty() && std::filesystem::exists(currentConfig)) {
                auto profilesDir = ResolvePath(PROFILES_DIR);
                std::filesystem::create_directories(profilesDir);
                auto dest = profilesDir / (name + ".ini");
                std::filesystem::copy_file(currentConfig, dest, std::filesystem::copy_options::overwrite_existing);
                res.set_content(R"({"status":"ok"})", "application/json; charset=utf-8");
                return;
            }
            res.status = 400;
            res.set_content(R"({"status":"error","message":"Invalid name"})", "application/json; charset=utf-8");
        } catch (const std::exception& ex) {
            res.status = 400;
            res.set_content(std::string(R"({"status":"error","message":")") + ex.what() + "\"}", "application/json; charset=utf-8");
        }
    });

    // API: Browse folder
    g_server->Post("/api/browse_folder", [](const httplib::Request&, httplib::Response& res) {
        std::string folder = PickFolderNative();
        json out = {{"folder", folder}};
        res.set_content(out.dump(), "application/json; charset=utf-8");
    });

    // API: License info
    g_server->Get("/api/license", [](const httplib::Request&, httplib::Response& res) {
        auto auth = LicenseAuth::GetCachedAuthInfo();
        std::string hwidShort = auth.hwid.length() > 16 ? auth.hwid.substr(0, 16) + "..." : auth.hwid;
        json out = {
            {"status", auth.success ? "active" : "unverified"},
            {"expiry", auth.expiry.empty() ? "Permanent" : auth.expiry},
            {"hwid", hwidShort}
        };
        res.set_content(out.dump(), "application/json; charset=utf-8");
    });

    // API: Shutdown application
    g_server->Post("/api/shutdown", [](const httplib::Request&, httplib::Response& res) {
        res.set_content(R"({"status":"shutting_down"})", "application/json; charset=utf-8");
        std::thread([]() {
            std::this_thread::sleep_for(std::chrono::milliseconds(250));
            TriggerApplicationExit();
        }).detach();
    });

    std::error_code ec;
    std::filesystem::current_path(GetExeDir(), ec);

    g_isRunning.store(true);

    g_serverThread = std::thread([port]() {
        std::cout << "[WebUI] AiVision Web Control Center started on http://127.0.0.1:" << port << std::endl;
        g_server->listen("127.0.0.1", port);
    });

    // Auto-open browser
    std::string url = "http://127.0.0.1:" + std::to_string(port);
    ShellExecuteA(NULL, "open", url.c_str(), NULL, NULL, SW_SHOWNORMAL);
}

void StopWebServer() {
    if (!g_isRunning.load()) return;
    g_isRunning.store(false);

    if (g_server) {
        g_server->stop();
    }
    if (g_serverThread.joinable()) {
        g_serverThread.join();
    }

    delete g_server;
    g_server = nullptr;
    std::cout << "[WebUI] Web server stopped." << std::endl;
}

bool IsWebServerRunning() {
    return g_isRunning.load();
}

} // namespace WebUI
