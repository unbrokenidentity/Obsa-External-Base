#pragma once
#include <cstdint>
#include <atomic>

namespace offsets {
    inline std::atomic<uintptr_t> FakeDataModelPointer = 0x9b1ef88;
    inline std::atomic<uintptr_t> RealDataModel = 0x1f8;
    inline std::atomic<uintptr_t> GameLoaded = 0x5e8;

    inline std::atomic<uintptr_t> VisualEnginePointer = 0x8d17838;
    inline std::atomic<uintptr_t> ViewMatrix = 0x1b0;

    inline std::atomic<uintptr_t> Children = 0x70;
    inline std::atomic<uintptr_t> NameContainer = 0x68;
    inline std::atomic<uintptr_t> Name = 0x0;
    inline std::atomic<uintptr_t> StringLength = 0x10;

    inline std::atomic<uintptr_t> LocalPlayer = 0x118;
    inline std::atomic<uintptr_t> ModelInstance = 0x2d0;

    inline std::atomic<uintptr_t> Health = 0x184;
    inline std::atomic<uintptr_t> MaxHealth = 0x1a0;
    inline std::atomic<uintptr_t> Walkspeed = 0x1c8;
    inline std::atomic<uintptr_t> WalkspeedCheck = 0x39c;
    inline std::atomic<uintptr_t> MoveDirection = 0x134;
    inline std::atomic<uintptr_t> PlatformStand = 0x1d5;

    inline std::atomic<uintptr_t> Primitive = 0x178;
    inline std::atomic<uintptr_t> Position = 0xd4;
    inline std::atomic<uintptr_t> ValueBaseValue = 0x50;

    inline std::atomic<uintptr_t> PrimFlags = 0x1be;
    inline std::atomic<uintptr_t> AssemblyLinearVelocity = 0xe0;

    inline std::atomic<uintptr_t> Workspace = 0x168;
    inline std::atomic<uintptr_t> CurrentCamera = 0x4b0;
    inline std::atomic<uintptr_t> CameraRotation = 0xc0;
    inline std::atomic<uintptr_t> FieldOfView = 0x128;

    inline std::atomic<uintptr_t> Lighting_Brightness = 0x104;
    inline std::atomic<uintptr_t> Lighting_ClockTime = 0xb0;
    inline std::atomic<uintptr_t> Lighting_FogEnd = 0x118;
    inline std::atomic<uintptr_t> Lighting_GlobalShadows = 0x134;
    inline std::atomic<uintptr_t> Lighting_Ambient = 0xb8;
    inline std::atomic<uintptr_t> Lighting_OutdoorAmbient = 0xe8;
    inline std::atomic<uintptr_t> Lighting_ColorShift_Top = 0xc4;
    inline std::atomic<uintptr_t> Lighting_ColorShift_Bottom = 0xd0;
    inline std::atomic<uintptr_t> Lighting_EnvironmentDiffuseScale = 0x108;
    inline std::atomic<uintptr_t> Lighting_EnvironmentSpecularScale = 0x10c;
}
