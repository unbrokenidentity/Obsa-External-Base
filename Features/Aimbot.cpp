#include "Aimbot.h"
#include "../Common/Config.h"
#include "../Common/GameState.h"
#include "../Core/Memory.h"
#include "../Core/Offsets.h"
#include "../Overlay/Overlay.h"
#include "../SDK/RobloxSDK.h"
#include <algorithm>
#include <chrono>
#include <cmath>
#include <sstream>

extern Memory mem;
extern Overlay g_Overlay;

bool IsNameIgnored(std::string entityName, const char* ignoreList) {
    if (strlen(ignoreList) == 0) return false;

    std::transform(entityName.begin(), entityName.end(), entityName.begin(), ::tolower);

    std::string listStr = ignoreList;
    std::stringstream ss(listStr);
    std::string token;

    while (std::getline(ss, token, ',')) {
        token.erase(0, token.find_first_not_of(" \t\r\n"));
        token.erase(token.find_last_not_of(" \t\r\n") + 1);
        if (token.empty()) continue;

        std::transform(token.begin(), token.end(), token.begin(), ::tolower);

        if (entityName.find(token) != std::string::npos) {
            return true;
        }
    }
    return false;
}

Vector3 GetViewAnglesFromMatrix(const Matrix4& viewMatrix) {
    Vector3 angles;
    angles.x = atan2f(-viewMatrix.data[6], viewMatrix.data[10]) * 180.0f / 3.14159265f;
    angles.y = asinf(std::clamp(viewMatrix.data[2], -1.0f, 1.0f)) * 180.0f / 3.14159265f;
    angles.z = 0;
    return angles;
}

float CalculateYawDelta(const Vector3& from, const Vector3& to) {
    float delta = to.y - from.y;
    while (delta > 180) delta -= 360;
    while (delta < -180) delta += 360;
    return delta;
}

Vector3 GetForwardVector(const Matrix4& viewMatrix) {
    Vector3 forward;
    forward.x = viewMatrix.data[12];
    forward.y = viewMatrix.data[13];
    forward.z = viewMatrix.data[14];
    float len = forward.Length();
    if (len > 0) forward = forward * (1.0f / len);
    return forward;
}

void SensitivityCalibrator::Calibrate(const Matrix4& viewMatrix, int screenWidth, int screenHeight, const Vector3& localPos) {
    if (calibrating || isCalibrated) return;
    
    Vector3 forward = GetForwardVector(viewMatrix);
    referenceWorldPos = localPos + forward * 100.0f;
    
    Vector2 screenPos;
    float depth;
    if (!WorldToScreen(referenceWorldPos, screenPos, depth, viewMatrix, screenWidth, screenHeight)) {
        return;
    }
    
    initialScreenPos = screenPos;
    
    INPUT input = {};
    input.type = INPUT_MOUSE;
    input.mi.dx = 200;
    input.mi.dy = 0;
    input.mi.dwFlags = MOUSEEVENTF_MOVE;
    SendInput(1, &input, sizeof(INPUT));
    
    calibrating = true;
    calibrationStartTime = std::chrono::duration_cast<std::chrono::milliseconds>(
        std::chrono::steady_clock::now().time_since_epoch()).count();
    calibrationStep = 1;
}

void SensitivityCalibrator::Update(const Matrix4& viewMatrix, int screenWidth, int screenHeight, const Vector3& localPos) {
    if (!calibrating || isCalibrated) return;
    
    uint64_t now = std::chrono::duration_cast<std::chrono::milliseconds>(
        std::chrono::steady_clock::now().time_since_epoch()).count();
    
    if (now - calibrationStartTime > 100) {
        Vector2 currentScreenPos;
        float depth;
        if (!WorldToScreen(referenceWorldPos, currentScreenPos, depth, viewMatrix, screenWidth, screenHeight)) {
            calibrating = false;
            return;
        }
        
        float pixelDeltaX = fabsf(currentScreenPos.x - initialScreenPos.x);
        
        if (pixelDeltaX > 5.0f) {
            calibratedPixelsPerCount = pixelDeltaX / 200.0f;
            calibratedPixelsPerCount = std::clamp(calibratedPixelsPerCount, 0.01f, 10.0f);
            isCalibrated = true;
        }
        
        calibrating = false;
        calibrationStep = 0;
    }
}

void UpdateTargetHistory(const std::string& name, const Vector3& headPos, const Vector2& screenPos, 
                         std::vector<TargetHistory>& history) {
    auto it = std::find_if(history.begin(), history.end(), 
        [&name](const TargetHistory& h) { return h.name == name; });
    
    if (it == history.end()) {
        TargetHistory newHist;
        newHist.name = name;
        newHist.Add(headPos, screenPos);
        history.push_back(std::move(newHist));
    } else {
        it->Add(headPos, screenPos);
    }
    
    if (history.size() > 32) {
        auto now = std::chrono::duration_cast<std::chrono::milliseconds>(
            std::chrono::steady_clock::now().time_since_epoch()).count();
        history.erase(std::remove_if(history.begin(), history.end(),
            [now](const TargetHistory& h) {
                if (h.count == 0) return true;
                int newest = (h.index - 1 + 8) % 8;
                return (now - h.timestamps[newest]) > 2000;
            }), history.end());
    }
}

Vector3 PredictTargetPosition(const Vector3& currentPos, const Vector3& velocity, float predictionTime) {
    Vector3 predicted = currentPos + velocity * predictionTime;
    
    predicted.y += 0.5f * 196.2f * predictionTime * predictionTime;
    
    return predicted;
}

float CalculatePredictionTime(const Vector3& localPos, const Vector3& targetPos, float projectileSpeed) {
    float distance = localPos.Dist(targetPos);
    if (projectileSpeed <= 0) return distance / 1000.0f;
    return distance / projectileSpeed;
}

void ProcessAimbotTarget(const std::string& playerName, const Vector3& headPos, const Vector3& localPos, 
                         const Matrix4& viewMatrix, int screenWidth, int screenHeight, AimbotContext& ctx,
                         std::vector<TargetHistory>& history, uintptr_t playerPtr) {
    if (!cfg::aim_enabled || IsNameIgnored(playerName, cfg::aim_ignore_names)) return;

    Vector2 screenHead;
    float headDepth;
    if (WorldToScreen(headPos, screenHead, headDepth, viewMatrix, screenWidth, screenHeight)) {
        float dx = screenHead.x - ctx.screenCenterX;
        float dy = screenHead.y - ctx.screenCenterY;
        float distToCenter = sqrtf(dx * dx + dy * dy);
        if (distToCenter < cfg::aim_fov) {
            float dist3D = localPos.Dist(headPos);
            
            auto it = std::find_if(history.begin(), history.end(),
                [&playerName](const TargetHistory& h) { return h.name == playerName; });
            
            Vector3 velocity = { 0, 0, 0 };
            float predictionTime = 0.0f;
            
            if (cfg::aim_prediction.load() && it != history.end() && it->count >= 2) {
                velocity = it->GetVelocity();
                
                float frameTime = 1.0f / 60.0f;
                float projectileSpeed = 1000.0f;
                predictionTime = CalculatePredictionTime(localPos, headPos, projectileSpeed);
                predictionTime += frameTime;
                predictionTime = std::clamp(predictionTime, 0.0f, 0.5f);
                
                Vector3 predictedPos = PredictTargetPosition(headPos, velocity, predictionTime);
                
                Vector2 predictedScreen;
                float predDepth;
                if (WorldToScreen(predictedPos, predictedScreen, predDepth, viewMatrix, screenWidth, screenHeight)) {
                    dx = predictedScreen.x - ctx.screenCenterX;
                    dy = predictedScreen.y - ctx.screenCenterY;
                    distToCenter = sqrtf(dx * dx + dy * dy);
                    
                    if (distToCenter < cfg::aim_fov) {
                        screenHead = predictedScreen;
                    }
                }
            }
            
            float targetScore = distToCenter + (dist3D * 0.5f);
            if (targetScore < ctx.bestScore) {
                ctx.bestScore = targetScore;
                ctx.bestScreen = screenHead;
                ctx.hasTarget = true;
                ctx.targetPlayerPtr = playerPtr;
                ctx.targetVelocity = velocity;
                ctx.lastTargetPos = headPos;
                ctx.predictionTime = predictionTime;
            }
        }
    }
}

void ApplyAimbot(const AimbotContext& ctx, PIDController& pid, std::vector<TargetHistory>& history) {
    static float accumX = 0.0f;
    static float accumY = 0.0f;

    if (!cfg::aim_enabled || !ctx.hasTarget || !(GetAsyncKeyState(cfg::aim_key) & 0x8000)) {
        pid.Reset();
        accumX = 0.0f;
        accumY = 0.0f;
        return;
    }

    if (cfg::aim_auto_calibrate.load() && !SensitivityCalibrator::Get().IsCalibrated()) {
        SensitivityCalibrator::Get().Update(ctx.viewMatrix, g_Overlay.screenWidth, g_Overlay.screenHeight, ctx.localPos);

        if (!SensitivityCalibrator::Get().IsCalibrated() && !SensitivityCalibrator::Get().IsCalibrating()) {
            SensitivityCalibrator::Get().Calibrate(ctx.viewMatrix, g_Overlay.screenWidth, g_Overlay.screenHeight, ctx.localPos);
        }
    }

    float deltaX = ctx.bestScreen.x - ctx.screenCenterX;
    float deltaY = ctx.bestScreen.y - ctx.screenCenterY;

    if (fabsf(deltaX) < 1.5f && fabsf(deltaY) < 1.5f) {
        pid.Reset();
        accumX = 0.0f;
        accumY = 0.0f;
        return;
    }

    float sensitivity = 1.0f;
    if (cfg::aim_auto_calibrate.load() && SensitivityCalibrator::Get().IsCalibrated()) {
        sensitivity = std::clamp(1.0f / SensitivityCalibrator::Get().GetPixelsPerCount(), 0.1f, 5.0f);
    }

    float smooth = cfg::aim_smooth.load();
    smooth = std::clamp(smooth, 1.0f, 50.0f);

    float pidKp = 1.0f / smooth;
    float pidKd = 0.05f / smooth;
    pid.kp = pidKp;
    pid.kd = pidKd;
    pid.ki = 0.0f;

    uint64_t now = std::chrono::duration_cast<std::chrono::milliseconds>(
        std::chrono::steady_clock::now().time_since_epoch()).count();
    float dt = 0.016f;
    if (pid.lastTime > 0) {
        dt = (now - pid.lastTime) / 1000.0f;
        dt = std::clamp(dt, 0.001f, 0.1f);
    }
    pid.lastTime = now;

    Vector2 pidOutput = pid.Update(deltaX, deltaY, dt);

    float moveX = std::clamp(pidOutput.x * sensitivity, -50.0f, 50.0f);
    float moveY = std::clamp(pidOutput.y * sensitivity, -50.0f, 50.0f);

    accumX += moveX;
    accumY += moveY;

    LONG dx = (LONG)accumX;
    LONG dy = (LONG)accumY;
    accumX -= (float)dx;
    accumY -= (float)dy;

    if (dx != 0 || dy != 0) {
        INPUT input = {};
        input.type = INPUT_MOUSE;
        input.mi.dx = dx;
        input.mi.dy = dy;
        input.mi.dwFlags = MOUSEEVENTF_MOVE;
        SendInput(1, &input, sizeof(INPUT));
    }

    if (ctx.targetPlayerPtr != 0) {
        auto it = std::find_if(history.begin(), history.end(),
            [ctx](const TargetHistory& h) {
                return h.count > 0 && (h.positions[(h.index - 1 + 8) % 8].x == ctx.lastTargetPos.x &&
                                        h.positions[(h.index - 1 + 8) % 8].y == ctx.lastTargetPos.y &&
                                        h.positions[(h.index - 1 + 8) % 8].z == ctx.lastTargetPos.z);
            });
        if (it != history.end() && it->count >= 2) {
            Vector3 currentVel = it->GetVelocity();
            float velChange = (currentVel - ctx.targetVelocity).Length();
            if (velChange > 50.0f) {
                pid.Reset();
            }
        }
    }
}