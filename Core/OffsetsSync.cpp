#include "OffsetsSync.h"
#include "Offsets.h"
#include "../Common/InternetHandle.h"
#include <Windows.h>
#include <wininet.h>
#include <iostream>
#include <sstream>
#include <unordered_map>

namespace {
    std::string TrimRight(std::string s) {
        size_t pos = s.find_last_not_of(" \n\r\t");
        if (pos == std::string::npos) return "";
        s.erase(pos + 1);
        return s;
    }

    bool QueryHttpStatus200(HINTERNET hUrl) {
        DWORD statusCode = 0;
        DWORD statusSize = sizeof(statusCode);
        if (!HttpQueryInfoA(hUrl, HTTP_QUERY_STATUS_CODE | HTTP_QUERY_FLAG_NUMBER, &statusCode, &statusSize, NULL)) {
            return false;
        }
        return statusCode == 200;
    }

    std::string DownloadHttpsText(const std::string& url, bool& ok) {
        ok = false;
        auto hInternet = MakeInternetHandle(InternetOpenA("ObsaExternal", INTERNET_OPEN_TYPE_DIRECT, NULL, NULL, 0));
        if (!hInternet) return "";

        auto hUrl = MakeInternetHandle(InternetOpenUrlA(hInternet.get(), url.c_str(), NULL, 0, INTERNET_FLAG_RELOAD, 0));
        if (!hUrl) return "";

        if (!QueryHttpStatus200(hUrl.get())) return "";

        std::string data;
        char buffer[4096];
        DWORD bytesRead = 0;
        while (InternetReadFile(hUrl.get(), buffer, sizeof(buffer), &bytesRead) && bytesRead > 0) {
            data.append(buffer, bytesRead);
        }

        ok = !data.empty();
        return data;
    }
}

std::string GetLatestRobloxVersionHash() {
    bool ok = false;
    std::string response = DownloadHttpsText("https://clientsettingscdn.roblox.com/v2/client-version/WindowsPlayer", ok);
    if (ok) {
        std::string searchKey = "\"clientVersionUpload\":\"";
        size_t pos = response.find(searchKey);
        if (pos != std::string::npos) {
            pos += searchKey.length();
            size_t endPos = response.find("\"", pos);
            if (endPos != std::string::npos) {
                return response.substr(pos, endPos - pos);
            }
        }
    }

    std::string vexorVersion = TrimRight(DownloadHttpsText("https://getvexor.fyi/roblox/version", ok));
    if (ok && vexorVersion.find("version-") != std::string::npos) {
        return vexorVersion;
    }

    return "";
}

bool IsVersionValid(std::string version) {
    if (version.empty()) return false;

    auto hInternet = MakeInternetHandle(InternetOpenA("ObsaExternal", INTERNET_OPEN_TYPE_DIRECT, NULL, NULL, 0));
    if (!hInternet) return false;

    std::string url = "https://getvexor.fyi/" + version + "/offsets.hpp";
    auto hUrl = MakeInternetHandle(InternetOpenUrlA(hInternet.get(), url.c_str(), NULL, 0, INTERNET_FLAG_RELOAD, 0));
    if (!hUrl) return false;

    return QueryHttpStatus200(hUrl.get());
}

void FetchOffsets(std::string version) {
    std::cout << "syncing configuration..." << std::endl;

    bool ok = false;
    std::string data;

    if (!version.empty()) {
        std::string versionUrl = "https://getvexor.fyi/" + version + "/offsets.hpp";
        data = DownloadHttpsText(versionUrl, ok);
        if (!ok) {
            std::cout << "[WARN] Version " << version << " not found, falling back to live offsets..." << std::endl;
        }
    }

    if (!ok) {
        data = DownloadHttpsText("https://getvexor.fyi/offsets.hpp", ok);
    }

    if (!ok || data.empty() || data.find("<html") != std::string::npos) {
        std::cout << "configuration sync failed. Using defaults." << std::endl;
        return;
    }

    std::istringstream stream(data);
    std::string line;
    std::string currentNamespace = "";
    int updatedCount = 0;

    static const std::unordered_map<std::string, std::atomic<uintptr_t>*> offsetMap = {
        { "FakeDataModel.Pointer", &offsets::FakeDataModelPointer },
        { "FakeDataModel.RealDataModel", &offsets::RealDataModel },
        { "DataModel.GameLoaded", &offsets::GameLoaded },
        { "DataModel.Workspace", &offsets::Workspace },
        { "Workspace.CurrentCamera", &offsets::CurrentCamera },
        { "Camera.Rotation", &offsets::CameraRotation },
        { "Camera.FieldOfView", &offsets::FieldOfView },
        { "VisualEngine.Pointer", &offsets::VisualEnginePointer },
        { "VisualEngine.ViewMatrix", &offsets::ViewMatrix },
        { "Instance.ChildrenStart", &offsets::Children },
        { "Instance.NameContainer", &offsets::NameContainer },
        { "Instance.Name", &offsets::Name },
        { "Misc.StringLength", &offsets::StringLength },
        { "Player.LocalPlayer", &offsets::LocalPlayer },
        { "Player.ModelInstance", &offsets::ModelInstance },
        { "Humanoid.Health", &offsets::Health },
        { "Humanoid.MaxHealth", &offsets::MaxHealth },
        { "Humanoid.MoveDirection", &offsets::MoveDirection },
        { "Humanoid.Walkspeed", &offsets::Walkspeed },
        { "Humanoid.WalkspeedCheck", &offsets::WalkspeedCheck },
        { "Humanoid.PlatformStand", &offsets::PlatformStand },
        { "BasePart.Primitive", &offsets::Primitive },
        { "Primitive.Position", &offsets::Position },
        { "Primitive.Flags", &offsets::PrimFlags },
        { "Primitive.AssemblyLinearVelocity", &offsets::AssemblyLinearVelocity },
        { "Lighting.Brightness", &offsets::Lighting_Brightness },
        { "Lighting.ClockTime", &offsets::Lighting_ClockTime },
        { "Lighting.FogEnd", &offsets::Lighting_FogEnd },
        { "Lighting.GlobalShadows", &offsets::Lighting_GlobalShadows },
        { "Lighting.Ambient", &offsets::Lighting_Ambient },
        { "Lighting.OutdoorAmbient", &offsets::Lighting_OutdoorAmbient },
        { "Lighting.ColorShift_Top", &offsets::Lighting_ColorShift_Top },
        { "Lighting.ColorShift_Bottom", &offsets::Lighting_ColorShift_Bottom },
        { "Lighting.EnvironmentDiffuseScale", &offsets::Lighting_EnvironmentDiffuseScale },
        { "Lighting.EnvironmentSpecularScale", &offsets::Lighting_EnvironmentSpecularScale },
    };

    while (std::getline(stream, line)) {
        size_t nsPos = line.find("namespace ");
        if (nsPos != std::string::npos) {
            size_t start = nsPos + 10;
            size_t end = line.find("{", start);
            if (end != std::string::npos) {
                currentNamespace = TrimRight(line.substr(start, end - start));
            }
        }

        size_t valPos = line.find("= 0x");
        if (valPos != std::string::npos) {
            std::string varPart = TrimRight(line.substr(0, valPos));
            std::string valPart = line.substr(valPos + 2);

            size_t semi = valPart.find(";");
            if (semi != std::string::npos) valPart = valPart.substr(0, semi);
            valPart = TrimRight(valPart);

            size_t lastSpace = varPart.find_last_of(" \t");
            std::string varName = (lastSpace != std::string::npos) ? varPart.substr(lastSpace + 1) : varPart;

            try {
                uintptr_t value = std::stoull(valPart, nullptr, 16);
                std::string fullKey = currentNamespace + "." + varName;
                auto it = offsetMap.find(fullKey);
                if (it != offsetMap.end()) {
                    it->second->store(value);
                    updatedCount++;
                }
            }
            catch (...) {}
        }
    }

    std::cout << "configuration synced successfully (" << updatedCount << " offsets)." << std::endl;
}