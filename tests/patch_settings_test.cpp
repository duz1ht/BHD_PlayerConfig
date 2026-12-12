#include <cstdio>

#include "patch_settings.h"

#define CHECK(condition) \
    do { if (!(condition)) { std::fprintf(stderr, "Check failed at line %d: %s\n", \
                                           __LINE__, #condition); return 1; } } while (false)

namespace {
using namespace patch_settings;
using hud_aspect_ratio::Mode;

struct TemporaryIni {
    wchar_t path[MAX_PATH]{};

    ~TemporaryIni() {
        if (*path) DeleteFileW(path);
    }
};

struct RotationCase {
    const wchar_t* highFrequency;
    const wchar_t* independent;
    CameraRotation mode;
    bool conflict;
};
}

int main() {
    wchar_t shippedIni[MAX_PATH]{};
    BuildIniPath(shippedIni);
    CHECK(GetFileAttributesW(shippedIni) != INVALID_FILE_ATTRIBUTES);
    for (const auto& setting : Toggles) {
        const auto packagedDefault = GetPrivateProfileIntW(Section, setting.key, 2, shippedIni);
        if (packagedDefault != static_cast<UINT>(setting.defaultValue)) {
            std::fwprintf(stderr, L"Packaged INI default differs for %ls\n", setting.key);
            return 1;
        }
    }
    const auto packagedRotation = ReadCameraRotation(shippedIni);
    CHECK(packagedRotation.mode == DefaultCameraRotation && !packagedRotation.conflictingKeys);
    CHECK(GetPrivateProfileIntW(Section, HighFrequencyCameraKey, 2, shippedIni) == 0);
    CHECK(GetPrivateProfileIntW(Section, IndependentCameraRotationKey, 2, shippedIni) == 1);
    CHECK(GetPrivateProfileIntW(Section, HudAspectModeKey, -1, shippedIni) ==
          static_cast<UINT>(hud_aspect_ratio::DefaultMode));
    CHECK(GetPrivateProfileIntW(Section, ModelDetailKey, 0, shippedIni) == 1);

    wchar_t directory[MAX_PATH]{};
    CHECK(GetModuleFileNameW(nullptr, directory, MAX_PATH) > 0);
    CHECK(PathRemoveFileSpecW(directory));
    TemporaryIni ini;
    CHECK(GetTempFileNameW(directory, L"bhd", 0, ini.path) != 0);

    for (std::size_t i = 0; i < Toggles.size(); ++i) {
        const auto toggle = static_cast<Toggle>(i);
        const bool expected = Describe(toggle).defaultValue;
        CHECK(ReadToggle(ini.path, toggle) == expected);
        CHECK(WriteToggle(ini.path, toggle, !expected));
        CHECK(ReadToggle(ini.path, toggle) != expected);
    }

    const RotationCase rotationCases[]{
        {nullptr, nullptr, CameraRotation::Independent, false},
        {L"0", nullptr, CameraRotation::Original, false},
        {L"1", nullptr, CameraRotation::HighFrequency, false},
        {L"2", nullptr, CameraRotation::Independent, true},
        {nullptr, L"0", CameraRotation::Original, false},
        {L"1", L"0", CameraRotation::HighFrequency, false},
        {L"1", L"1", CameraRotation::Independent, true},
    };
    for (const auto& test : rotationCases) {
        CHECK(WritePrivateProfileStringW(Section, HighFrequencyCameraKey, test.highFrequency, ini.path));
        CHECK(WritePrivateProfileStringW(Section, IndependentCameraRotationKey, test.independent, ini.path));
        const auto result = ReadCameraRotation(ini.path);
        CHECK(result.mode == test.mode && result.conflictingKeys == test.conflict);
    }
    for (const auto mode : {CameraRotation::Independent, CameraRotation::HighFrequency,
                            CameraRotation::Original}) {
        CHECK(WriteCameraRotation(ini.path, mode));
        const auto result = ReadCameraRotation(ini.path);
        CHECK(result.mode == mode && !result.conflictingKeys);
    }

    CHECK(ReadHudAspectMode(ini.path) == hud_aspect_ratio::DefaultMode);
    CHECK(WriteBool(ini.path, LegacyHudAspectKey, false));
    CHECK(ReadHudAspectMode(ini.path) == Mode::Original);
    CHECK(WriteBool(ini.path, LegacyHudAspectKey, true));
    CHECK(ReadHudAspectMode(ini.path) == Mode::FourThree);
    for (const auto mode : {Mode::Original, Mode::FourThree, Mode::Wide, Mode::Ultra,
                            Mode::SuperUltra, Mode::Adaptive}) {
        CHECK(WriteHudAspectMode(ini.path, mode));
        CHECK(ReadHudAspectMode(ini.path) == mode);
    }
    using model_detail::Profile;
    using model_detail::ScaleMetric;
    CHECK(ReadModelDetail(ini.path) == Profile::Original);
    CHECK(WritePrivateProfileStringW(Section, ModelDetailKey, L"5", ini.path));
    CHECK(ReadModelDetail(ini.path) == Profile::Original);
    for (const auto profile : {Profile::Original, Profile::Extended, Profile::VeryExtended, Profile::Maximum}) {
        CHECK(WriteModelDetail(ini.path, profile));
        CHECK(ReadModelDetail(ini.path) == profile);
    }
    CHECK(ScaleMetric(34000, 0, Profile::Original) == 34000);
    CHECK(ScaleMetric(34000, 0, Profile::Extended) == 200000);
    CHECK(ScaleMetric(67000, 1, Profile::VeryExtended) == 300000);
    CHECK(ScaleMetric(100000, 2, Profile::Maximum) == 400000);
    constexpr int maxMetric = (std::numeric_limits<int>::max)();
    CHECK(ScaleMetric(maxMetric, 2, Profile::Maximum) == maxMetric);
    return 0;
}
