#pragma once
#include "../Common/Math.h"
#include <string>
#include <vector>
#include <chrono>
#include <algorithm>

struct AimbotContext {
    float bestScore = 99999.0f;
    Vector2 bestScreen = { 0, 0 };
    bool hasTarget = false;
    float screenCenterX = 0.0f;
    float screenCenterY = 0.0f;
    uintptr_t targetPlayerPtr = 0;
    Vector3 targetVelocity = { 0, 0, 0 };
    Vector3 lastTargetPos = { 0, 0, 0 };
    float predictionTime = 0.0f;
    Vector3 localPos = { 0, 0, 0 };
    Matrix4 viewMatrix{};
};

struct TargetHistory {
    std::string name;
    Vector3 positions[8];
    Vector2 screenPositions[8];
    uint64_t timestamps[8];
    int count = 0;
    int index = 0;
    
    void Add(const Vector3& pos, const Vector2& screenPos) {
        positions[index] = pos;
        screenPositions[index] = screenPos;
        timestamps[index] = std::chrono::duration_cast<std::chrono::milliseconds>(
            std::chrono::steady_clock::now().time_since_epoch()).count();
        index = (index + 1) % 8;
        if (count < 8) count++;
    }
    
    Vector3 GetVelocity() const {
        if (count < 2) return { 0, 0, 0 };
        
        int newest = (index - 1 + 8) % 8;
        int oldest = (index - count + 8) % 8;
        
        float dt = (timestamps[newest] - timestamps[oldest]) / 1000.0f;
        if (dt <= 0.001f) return { 0, 0, 0 };
        
        Vector3 vel = positions[newest] - positions[oldest];
        return vel * (1.0f / dt);
    }
    
    bool IsValid(const std::string& checkName) const {
        return count >= 2 && name == checkName;
    }
};

struct PIDController {
    float kp = 1.0f, ki = 0.0f, kd = 0.1f;
    float integralX = 0.0f, integralY = 0.0f;
    float prevErrorX = 0.0f, prevErrorY = 0.0f;
    uint64_t lastTime = 0;
    
    void Reset() {
        integralX = integralY = 0.0f;
        prevErrorX = prevErrorY = 0.0f;
        lastTime = 0;
    }
    
    Vector2 Update(float errorX, float errorY, float dt) {
        if (dt <= 0) dt = 0.016f;
        
        integralX += errorX * dt;
        integralY += errorY * dt;
        
        integralX = std::clamp(integralX, -100.0f, 100.0f);
        integralY = std::clamp(integralY, -100.0f, 100.0f);
        
        float derivativeX = (errorX - prevErrorX) / dt;
        float derivativeY = (errorY - prevErrorY) / dt;
        
        float outputX = kp * errorX + ki * integralX + kd * derivativeX;
        float outputY = kp * errorY + ki * integralY + kd * derivativeY;
        
        prevErrorX = errorX;
        prevErrorY = errorY;
        
        return { outputX, outputY };
    }
};

class SensitivityCalibrator {
public:
    static SensitivityCalibrator& Get() {
        static SensitivityCalibrator instance;
        return instance;
    }
    
    void Calibrate(const Matrix4& viewMatrix, int screenWidth, int screenHeight, const Vector3& localPos);
    void Update(const Matrix4& viewMatrix, int screenWidth, int screenHeight, const Vector3& localPos);
    float GetPixelsPerCount() const { return calibratedPixelsPerCount; }
    bool IsCalibrated() const { return isCalibrated; }
    bool IsCalibrating() const { return calibrating; }
    void Reset() { isCalibrated = false; calibrating = false; }
    
private:
    SensitivityCalibrator() = default;
    float calibratedPixelsPerCount = 1.0f;
    bool isCalibrated = false;
    bool calibrating = false;
    Vector2 initialScreenPos = { 0, 0 };
    Vector3 referenceWorldPos = { 0, 0, 0 };
    uint64_t calibrationStartTime = 0;
    int calibrationStep = 0;
};

bool IsNameIgnored(std::string entityName, const char* ignoreList);
void ProcessAimbotTarget(const std::string& playerName, const Vector3& headPos, const Vector3& localPos, 
                         const Matrix4& viewMatrix, int screenWidth, int screenHeight, AimbotContext& ctx,
                         std::vector<TargetHistory>& history, uintptr_t playerPtr);
void ApplyAimbot(const AimbotContext& ctx, PIDController& pid, std::vector<TargetHistory>& history);
void UpdateTargetHistory(const std::string& name, const Vector3& headPos, const Vector2& screenPos, 
                         std::vector<TargetHistory>& history);