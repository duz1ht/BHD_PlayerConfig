#pragma once
#include <windows.h>
#include <array>
#include <cwchar>
#include "bandwidth_saving_policy.h"

namespace bandwidth_policy_config {

inline constexpr wchar_t Section[] = L"BandwidthSavingPolicy";
struct Option { int value; const wchar_t* label; };
struct Field {
    const wchar_t* key;
    const wchar_t* title;
    const wchar_t* description;
    int defaultValue;
    std::array<Option,6> options;
    int count;
};
inline constexpr std::array<Field,9> Fields{{
    {L"DistancePriorityStrength", L"Distance-Based Priority",
     L"Reduces update priority for distant players. Lower strength reduces the distance penalty.",100,
     {{{100,L"Original (100 to 0; 1000 units)"},{75,L"75% strength"},{50,L"50% strength"},{25,L"25% strength"},{0,L"Disabled (constant 100)"}}},5},
    {L"AnglePriorityStrength", L"Angle-Based Priority",
     L"Favors players in the recipient's viewing direction. Lower strength reduces this advantage.",100,
     {{{100,L"Original (2x to 8x)"},{75,L"75% strength"},{50,L"50% strength"},{25,L"25% strength"},{0,L"Disabled (1x)"}}},5},
    {L"OcclusionPriorityMultiplierX4", L"Occlusion-Based Priority",
     L"Favors players with an unobstructed line of sight. A multiplier of 1x removes that preference.",12,
     {{{12,L"Original (3x)"},{10,L"2.5x"},{8,L"2x"},{6,L"1.5x"},{4,L"Disabled (1x)"}}},5},
    {L"TeamPriorityMultiplierX4", L"Team-Based Priority",
     L"Favors opposing players. A multiplier of 1x treats both teams equally.",6,
     {{{6,L"Original (1.5x)"},{5,L"1.25x"},{4,L"Disabled (1x)"}}},3},
    {L"TrajectoryPriorityStrength", L"Trajectory Distance-Based Priority",
     L"Favors events whose trajectories pass nearer to the recipient. Lower strength reduces this preference.",100,
     {{{100,L"Original (1024 to 0)"},{75,L"75% strength"},{50,L"50% strength"},{25,L"25% strength"},{0,L"Disabled (constant 1024)"}}},5},
    {L"PlayerUpdateBudget", L"Player Update Budget",
     L"Maximum remote player entries selected per update cycle.",10,
     {{{10,L"Original (10)"},{15,L"15"},{20,L"20"},{30,L"30"},{40,L"40"},{50,L"Maximum (50)"}}},6},
    {L"WorldEntityUpdateBudget", L"World Entity Update Budget",
     L"Maximum world entity entries selected per update cycle.",8,
     {{{8,L"Original (8)"},{12,L"12"},{16,L"16"},{24,L"24"},{32,L"Maximum (32)"}}},5},
    {L"TrajectoryEventUpdateBudget", L"Trajectory Event Update Budget",
     L"Maximum trajectory-related events selected per update cycle.",12,
     {{{12,L"Original (12)"},{18,L"18"},{24,L"24"},{36,L"36"},{48,L"48"},{64,L"Maximum (64)"}}},6},
    {L"ClientRequestedPriorityBudget", L"Client-Requested Priority Budget",
     L"Maximum distinct players granted special priority from a client's requests. Rotation remains active.",2,
     {{{0,L"Disabled (0)"},{1,L"1"},{2,L"Original (2)"},{3,L"3"},{4,L"Maximum (4)"}}},5},
}};

using Values = std::array<int, Fields.size()>;
constexpr int Selection(const Field& field, int value) {
    for (int i=0;i<field.count;++i) if (field.options[i].value==value) return i;
    for (int i=0;i<field.count;++i) if (field.options[i].value==field.defaultValue) return i;
    return 0;
}
constexpr Values Defaults() {
    Values values{};
    for (std::size_t i=0;i<Fields.size();++i) values[i]=Fields[i].defaultValue;
    return values;
}
inline int ReadField(const wchar_t* path, const Field& field) {
    wchar_t value[32]{};
    const DWORD n=GetPrivateProfileStringW(Section,field.key,L"",value,32,path);
    if (!n || n>=31) return field.defaultValue;
    wchar_t* end=nullptr;
    const long number=std::wcstol(value,&end,10);
    if (end==value || *end!=L'\0' || number<0 || number>100) return field.defaultValue;
    return field.options[Selection(field,static_cast<int>(number))].value;
}
inline Values ReadValues(const wchar_t* path) {
    Values values{};
    for (std::size_t i=0;i<Fields.size();++i) values[i]=ReadField(path,Fields[i]);
    return values;
}
inline bool WriteField(const wchar_t* path, const Field& field, int value) {
    if (field.options[Selection(field,value)].value!=value) return false;
    wchar_t buffer[12]{};
    if (std::swprintf(buffer,sizeof(buffer)/sizeof(buffer[0]),L"%d",value)<0) return false;
    return WritePrivateProfileStringW(Section,field.key,buffer,path)!=0;
}
constexpr bandwidth_saving_policy::SpatialSettings ToSettings(const Values& v) {
    return bandwidth_saving_policy::Normalize({v[0],v[1],v[2],v[3],v[4],
        {v[5],v[6],v[7]},v[8]});
}

} // namespace bandwidth_policy_config
